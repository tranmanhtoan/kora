#include "media_slim.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QLibrary>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

#include <filesystem>
#include <system_error>
#include <utility>

#ifdef ZALOS_HAS_TURBOJPEG
#include <turbojpeg.h>
#endif

#ifdef Q_OS_WIN
#include <windows.h>
#include <mfapi.h>
#include <mftransform.h>
#else
#include <unistd.h>
#endif

namespace Zalos::Core::Offline::Slim {

namespace {

constexpr qint64 kMaxPhotoBytes = 32LL * 1024 * 1024;
constexpr double kWorthwhileRatio = 0.85;
constexpr double kMinVmaf = 93.0;
constexpr int kQualitySteps = 3;

struct ToolRun {
    bool ok{false};
    QString log;
};

ToolRun runTool(const QString& program, const QStringList& arguments, const Cancelled& cancelled) {
    QProcess process;
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
#ifdef Q_OS_WIN
    process.setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments* created) { created->flags |= IDLE_PRIORITY_CLASS; });
#else
    process.setChildProcessModifier([]() { [[maybe_unused]] const int level = ::nice(19); });
#endif
    process.start(program, arguments);
    while (!process.waitForFinished(200)) {
        if (process.state() == QProcess::NotRunning) return {};
        if (!cancelled->load()) continue;
        process.kill();
        process.waitForFinished();
        return {};
    }
    return {process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0,
            QString::fromUtf8(process.readAllStandardError())};
}

QStringList inputArguments(const QString& path) {
    return {QStringLiteral("-protocol_whitelist"), QStringLiteral("file"), QStringLiteral("-f"), QStringLiteral("mov"),
            QStringLiteral("-noautorotate"), QStringLiteral("-threads"), QStringLiteral("2"), QStringLiteral("-i"), path};
}

QStringList encoderArguments(bool nvenc, int step) {
    static constexpr int kNvencQuality[kQualitySteps] = {34, 31, 29};
    static constexpr int kX265Quality[kQualitySteps] = {26, 24, 22};
    const QStringList timing{QStringLiteral("-fps_mode"), QStringLiteral("passthrough"),
                             QStringLiteral("-enc_time_base"), QStringLiteral("demux")};
    if (nvenc) {
        return QStringList{QStringLiteral("-c:v"), QStringLiteral("hevc_nvenc"), QStringLiteral("-preset"), QStringLiteral("p7"),
                           QStringLiteral("-tune"), QStringLiteral("uhq"), QStringLiteral("-multipass"), QStringLiteral("fullres"),
                           QStringLiteral("-spatial-aq"), QStringLiteral("1"), QStringLiteral("-temporal-aq"), QStringLiteral("1"),
                           QStringLiteral("-rc"), QStringLiteral("vbr"), QStringLiteral("-b:v"), QStringLiteral("0"),
                           QStringLiteral("-cq"), QString::number(kNvencQuality[step])} + timing;
    }
    return QStringList{QStringLiteral("-c:v"), QStringLiteral("libx265"), QStringLiteral("-preset"), QStringLiteral("medium"),
                       QStringLiteral("-x265-params"), QStringLiteral("pools=2:log-level=error"),
                       QStringLiteral("-crf"), QString::number(kX265Quality[step])} + timing;
}

QString vmafFilter() {
    return QStringLiteral("[0:v]setpts=N/30/TB[slim];[1:v]setpts=N/30/TB[whole];"
                          "[slim][whole]libvmaf=n_threads=2:n_subsample=3");
}

bool playsHevc() {
#ifdef Q_OS_WIN
    using EnumTransforms = HRESULT(WINAPI*)(GUID, UINT32, const MFT_REGISTER_TYPE_INFO*, const MFT_REGISTER_TYPE_INFO*,
                                            IMFActivate***, UINT32*);
    const auto enumTransforms = reinterpret_cast<EnumTransforms>(QLibrary::resolve(QStringLiteral("mfplat"), "MFTEnumEx"));
    if (!enumTransforms) return false;
    const MFT_REGISTER_TYPE_INFO input{MFMediaType_Video, MFVideoFormat_HEVC};
    IMFActivate** found = nullptr;
    UINT32 count = 0;
    if (FAILED(enumTransforms(MFT_CATEGORY_VIDEO_DECODER, MFT_ENUM_FLAG_ALL, &input, nullptr, &found, &count))) return false;
    for (UINT32 i = 0; i < count; ++i) found[i]->Release();
    CoTaskMemFree(found);
    return count > 0;
#else
    return true;
#endif
}

#ifdef ZALOS_HAS_TURBOJPEG
bool endsWithPicture(const QByteArray& jpeg) {
    const auto at = [&jpeg](qsizetype i) { return static_cast<unsigned char>(jpeg.at(i)); };
    qsizetype i = 2;
    while (i + 2 <= jpeg.size()) {
        const unsigned char marker = at(i + 1);
        if (at(i) != 0xFF || marker == 0xFF) {
            ++i;
        } else if (marker == 0xD9) {
            return i + 2 == jpeg.size();
        } else if (marker <= 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
            i += 2;
        } else {
            if (i + 4 > jpeg.size()) return false;
            i += 2 + (at(i + 2) << 8) + at(i + 3);
        }
    }
    return false;
}
#endif

Result checkContent(const Job& job) {
    QFile file(job.path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    Result result;
    result.originalSize = file.size();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (job.kind != QLatin1String("photos") || file.size() > kMaxPhotoBytes) {
        if (!hash.addData(&file)) return {};
        result.contentHash = QString::fromLatin1(hash.result().toHex());
        return result;
    }
    const QByteArray bytes = file.readAll();
    hash.addData(bytes);
    result.contentHash = QString::fromLatin1(hash.result().toHex());
    if (const auto slim = optimizedJpeg(bytes)) {
        QFile out(job.tempPath);
        if (out.open(QIODevice::WriteOnly) && out.write(*slim) == slim->size() && out.flush()) result.slimSize = slim->size();
    }
    return result;
}

Result reencode(const Job& job, const Cancelled& cancelled) {
    Result result;
    result.originalSize = QFileInfo(job.path).size();
    const QStringList quiet{QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-nostats")};
    static const QRegularExpression h264(QStringLiteral("Video: h264\\b"));
    static const QRegularExpression underTwentyMinutes(QStringLiteral("Duration: 00:[01]\\d:"));
    const QString about = runTool(job.encoder, quiet + inputArguments(job.path), cancelled).log;
    if (!about.contains(h264) || !about.contains(underTwentyMinutes)) return result;

    static const QRegularExpression score(QStringLiteral("VMAF score: ([\\d.]+)"));
    bool nvenc = job.nvenc;
    const auto encode = [&](int step) {
        return runTool(job.encoder, quiet
            + QStringList{QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-xerror"), QStringLiteral("-y")}
            + inputArguments(job.path)
            + QStringList{QStringLiteral("-map"), QStringLiteral("0:v:0"), QStringLiteral("-map"), QStringLiteral("0:a?"),
                          QStringLiteral("-c:a"), QStringLiteral("copy")}
            + encoderArguments(nvenc, step)
            + QStringList{QStringLiteral("-tag:v"), QStringLiteral("hvc1"), QStringLiteral("-movflags"),
                          QStringLiteral("+faststart"), QStringLiteral("-f"), QStringLiteral("mp4"), job.tempPath},
            cancelled).ok;
    };
    for (int step = 0; step < kQualitySteps && !cancelled->load(); ++step) {
        if (!encode(step) && (!std::exchange(nvenc, false) || !encode(step))) return result;
        const qint64 slimSize = QFileInfo(job.tempPath).size();
        if (slimSize <= 0 || double(slimSize) > double(result.originalSize) * kWorthwhileRatio) return result;
        const ToolRun compared = runTool(job.encoder, quiet + inputArguments(job.tempPath) + inputArguments(job.path)
            + QStringList{QStringLiteral("-lavfi"), vmafFilter(), QStringLiteral("-f"), QStringLiteral("null"), QStringLiteral("-")},
            cancelled);
        if (!compared.ok) return result;
        if (score.match(compared.log).captured(1).toDouble() < kMinVmaf) continue;
        result.slimSize = slimSize;
        return result;
    }
    return result;
}

}

std::optional<QByteArray> optimizedJpeg(const QByteArray& jpeg) {
#ifdef ZALOS_HAS_TURBOJPEG
    constexpr int kMaxPixels = 64 * 1000 * 1000;
    if (!jpeg.startsWith("\xFF\xD8\xFF") || !endsWithPicture(jpeg)) return std::nullopt;
    const std::unique_ptr<void, void (*)(tjhandle)> codec(tj3Init(TJINIT_TRANSFORM), &tj3Destroy);
    if (!codec) return std::nullopt;
    tj3Set(codec.get(), TJPARAM_STOPONWARNING, 1);
    tj3Set(codec.get(), TJPARAM_SCANLIMIT, 500);
    tj3Set(codec.get(), TJPARAM_MAXPIXELS, kMaxPixels);
    tjtransform transform{};
    transform.op = TJXOP_NONE;
    transform.options = TJXOPT_OPTIMIZE;
    unsigned char* out = nullptr;
    size_t outSize = 0;
    QByteArray slim;
    if (tj3Transform(codec.get(), reinterpret_cast<const unsigned char*>(jpeg.constData()), size_t(jpeg.size()), 1, &out, &outSize,
                     &transform) == 0) {
        slim = QByteArray(reinterpret_cast<const char*>(out), qsizetype(outSize));
    }
    tj3Free(out);
    if (slim.isEmpty() || slim.size() >= jpeg.size()) return std::nullopt;
    return slim;
#else
    Q_UNUSED(jpeg);
    return std::nullopt;
#endif
}

VideoTools findVideoTools() {
    VideoTools tools;
    tools.plays = playsHevc();
    const QString encoder = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (encoder.isEmpty()) return tools;
    const auto never = std::make_shared<std::atomic_bool>(false);
    const QStringList quiet{QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-nostdin")};
    const QStringList picture{QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("color=s=256x256:d=0.2")};
    const QStringList discard{QStringLiteral("-f"), QStringLiteral("null"), QStringLiteral("-")};
    const auto works = [&](const QStringList& arguments) { return runTool(encoder, quiet + arguments + discard, never).ok; };
    if (!works(picture + picture + QStringList{QStringLiteral("-lavfi"), vmafFilter()})) return tools;
    tools.nvenc = works(picture + encoderArguments(true, 0));
    if (tools.nvenc || works(picture + encoderArguments(false, 0))) tools.encoder = encoder;
    return tools;
}

Result shrink(const Job& job, const Cancelled& cancelled) {
    const Result result = job.encoder.isEmpty() ? checkContent(job) : reencode(job, cancelled);
    if (result.slimSize == 0) QFile::remove(job.tempPath);
    return result;
}

bool linkFile(const QString& source, const QString& target) {
    std::error_code error;
    std::filesystem::create_hard_link(QFileInfo(source).filesystemFilePath(), QFileInfo(target).filesystemFilePath(), error);
    return !error;
}

bool moveOver(const QString& source, const QString& target) {
    std::error_code error;
    std::filesystem::rename(QFileInfo(source).filesystemFilePath(), QFileInfo(target).filesystemFilePath(), error);
    return !error;
}

bool runningOnBattery() {
#ifdef Q_OS_WIN
    SYSTEM_POWER_STATUS status{};
    return GetSystemPowerStatus(&status) && status.ACLineStatus == 0;
#else
    return false;
#endif
}

}
