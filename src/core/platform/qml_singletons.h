#pragma once

#include <QJSEngine>
#include <QtQml/qqml.h>
#include <QtQml/qqmlregistration.h>

#include "network/zalo_client.h"
#include "platform/system_tray.h"
#include "platform/screen_recorder.h"
#include "media/voice_playback.h"
#include "media/voice_recorder.h"
#include "models/cloud_items_model.h"
#include "models/emoji_catalog.h"
#include "models/message_search_model.h"
#include "models/rich_composer.h"
#include "platform/account_profiles.h"
#include "platform/app_lock.h"
#include "platform/policy.h"
#include "platform/notification_rules.h"
#include "platform/popup_notifications.h"
#include "ai/ai_assistant.h"
#include "search/semantic_search.h"
#include "mcp/mcp_server.h"
#include "platforms/platform_manager.h"
#include "platform/diagnostics.h"
#include "platform/shortcut_map.h"
#include "platform/storage_manager.h"
#include "network/bank_directory.h"
#include "network/message_translator.h"
#include "network/hidden_chats.h"
#include "backup/backup_engine.h"
#include "models/poll_view.h"
#include "models/variant_row_model.h"
#include "models/selection_set.h"
#include "models/conversation_shared_model.h"
#include "views/map_views.h"
#include "views/label_views.h"
#include "views/notification_center_views.h"
#include "views/bank_views.h"
#include "views/business_views.h"
#include "views/settings_views.h"
#include "views/social_views.h"
#include "views/media_views.h"
#include "views/avatar_views.h"
#include "views/chat_pin_views.h"
#include "views/chat_reaction_views.h"
#include "views/chat_suggest_views.h"
#include "views/file_state_views.h"
#include "views/chat_composer_views.h"
#include "views/chat_scroll_views.h"
#include "views/chat_controller_views.h"
#include "views/message_extra_views.h"
#include "platform/input_method_control.h"
#include "platform/input_activity.h"
#include "platform/risk_notice.h"
#include "call/call_views.h"
#include "platform/text_utils.h"
#include "platform/popup_placement.h"
#include "platform/variant_roles.h"
#include "platform/theme_manager.h"
#include "ocr/picture_text.h"
#include "pdf/pdf_document.h"
#include "pdf/pdf_opener.h"
#include "pdf/pdf_view.h"

class QQmlEngine;

namespace Zalos::QmlSingletons {

template <typename T>
T* existingInstance() {
    if (!T::s_instance) new T();
    QJSEngine::setObjectOwnership(T::s_instance, QJSEngine::CppOwnership);
    return T::s_instance;
}

struct ZaloClientSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Network::ZaloClient)
    QML_NAMED_ELEMENT(ZaloClient)
    QML_SINGLETON
public:
    static Zalos::Core::Network::ZaloClient* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Network::ZaloClient>();
    }
};

struct ThemeManagerSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::ThemeManager)
    QML_NAMED_ELEMENT(ThemeManager)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::ThemeManager* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::ThemeManager>();
    }
};

struct InputMethodControlSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::InputMethodControl)
    QML_NAMED_ELEMENT(InputMethodControl)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::InputMethodControl* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::InputMethodControl>();
    }
};

struct RiskNoticeSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::RiskNotice)
    QML_NAMED_ELEMENT(RiskNotice)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::RiskNotice* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::RiskNotice>();
    }
};

struct InputActivitySingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::InputActivity)
    QML_NAMED_ELEMENT(InputActivity)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::InputActivity* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::InputActivity>();
    }
};

struct TextUtilsSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::TextUtils)
    QML_NAMED_ELEMENT(TextUtils)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::TextUtils* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::TextUtils>();
    }
};

struct PopupPlacementSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::PopupPlacement)
    QML_NAMED_ELEMENT(PopupPlacement)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::PopupPlacement* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::PopupPlacement>();
    }
};

struct VariantRolesSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::VariantRoles)
    QML_NAMED_ELEMENT(VariantRoles)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::VariantRoles* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::VariantRoles>();
    }
};

struct TrayControllerSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::SystemTrayController)
    QML_NAMED_ELEMENT(TrayController)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::SystemTrayController* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::SystemTrayController>();
    }
};

struct CloudBackupSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Backup::BackupEngine)
    QML_NAMED_ELEMENT(CloudBackup)
    QML_SINGLETON
public:
    static Zalos::Core::Backup::BackupEngine* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Backup::BackupEngine>();
    }
};

struct PolicySingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::Policy)
    QML_NAMED_ELEMENT(Policy)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::Policy* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::Policy>();
    }
};

struct NotificationRulesSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::NotificationRules)
    QML_NAMED_ELEMENT(NotificationRules)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::NotificationRules* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::NotificationRules>();
    }
};

struct DiagnosticsSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::Diagnostics)
    QML_NAMED_ELEMENT(Diagnostics)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::Diagnostics* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::Diagnostics>();
    }
};

struct AccountsSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::AccountProfiles)
    QML_NAMED_ELEMENT(Accounts)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::AccountProfiles* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::AccountProfiles>();
    }
};

struct ScreenRecorderSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::ScreenRecorder)
    QML_NAMED_ELEMENT(ScreenRecorder)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::ScreenRecorder* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::ScreenRecorder>();
    }
};

struct HiddenChatsForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Network::HiddenChats)
    QML_ANONYMOUS
};

struct MessageTranslatorForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Network::MessageTranslator)
    QML_ANONYMOUS
};

struct BankDirectoryForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Network::BankDirectory)
    QML_ANONYMOUS
};

struct VoicePlaybackForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Media::VoicePlayback)
    QML_ANONYMOUS
};

struct VoiceRecorderForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Media::VoiceRecorder)
    QML_ANONYMOUS
};

struct PollViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::PollView)
    QML_NAMED_ELEMENT(PollView)
    QML_UNCREATABLE("Use ZaloClient.pollObject")
};
struct PollOptionViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::PollOptionView)
    QML_NAMED_ELEMENT(PollOptionView)
    QML_UNCREATABLE("Read it from PollView.options")
};
struct PollVoterViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::PollVoterView)
    QML_NAMED_ELEMENT(PollVoterView)
    QML_UNCREATABLE("Read it from PollOptionView.voters")
};
struct PollVoteDraftForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::PollVoteDraft)
    QML_NAMED_ELEMENT(PollVoteDraft)
};
struct PollCreateDraftForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::PollCreateDraft)
    QML_NAMED_ELEMENT(PollCreateDraft)
};
struct CallMemberViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Call::CallMemberView)
    QML_NAMED_ELEMENT(CallMemberView)
    QML_UNCREATABLE("Read it from ZaloClient.calls.groupMembers")
};
struct CallVideoSourceViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Call::CallVideoSourceView)
    QML_NAMED_ELEMENT(CallVideoSourceView)
    QML_UNCREATABLE("Read it from ZaloClient.calls.groupVideoSources")
};
struct CallScreenSourceViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Call::CallScreenSourceView)
    QML_NAMED_ELEMENT(CallScreenSourceView)
    QML_UNCREATABLE("Read it from ZaloClient.calls.screenSources")
};
struct CallDeviceViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Call::CallDeviceView)
    QML_NAMED_ELEMENT(CallDeviceView)
    QML_UNCREATABLE("Read it from ZaloClient.calls device lists")
};
struct LabelViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::LabelView)
    QML_NAMED_ELEMENT(LabelView)
    QML_UNCREATABLE("Read it from ZaloClient.labelRows.rows")
};

struct LabelRowsViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::LabelRowsView)
    QML_ANONYMOUS
};

struct ConversationMenuStateForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ConversationMenuState)
    QML_NAMED_ELEMENT(ConversationMenuState)
    QML_UNCREATABLE("Read it from ZaloClient.menuStateOf")
};

struct ConversationBulkStateForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ConversationBulkState)
    QML_NAMED_ELEMENT(ConversationBulkState)
    QML_UNCREATABLE("Read it from ZaloClient.bulkStateOf")
};

struct ShortcutKeysViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ShortcutKeysView)
    QML_ANONYMOUS
};

struct ShortcutLayoutForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ShortcutLayout)
    QML_NAMED_ELEMENT(ShortcutLayout)
};

struct ShortcutGroupViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ShortcutGroupView)
    QML_NAMED_ELEMENT(ShortcutGroupView)
    QML_UNCREATABLE("Read it from ShortcutLayout.groupAt")
};

struct ShortcutCommandViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ShortcutCommandView)
    QML_NAMED_ELEMENT(ShortcutCommandView)
    QML_UNCREATABLE("Read it from ShortcutGroupView.commands")
};

struct OptionListModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::OptionListModel)
    QML_NAMED_ELEMENT(OptionListModel)
};

struct BackupFileCheckForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::BackupFileCheck)
    QML_NAMED_ELEMENT(BackupFileCheck)
};

struct QrCodeViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::QrCodeView)
    QML_NAMED_ELEMENT(QrCodeView)
};

struct BankQrViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::BankQrView)
    QML_NAMED_ELEMENT(BankQrView)
};

struct BankHintsViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::BankHintsView)
    QML_NAMED_ELEMENT(BankHintsView)
};

struct BankSearchViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::BankSearchView)
    QML_NAMED_ELEMENT(BankSearchView)
};

struct BankHintViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::BankHintView)
    QML_NAMED_ELEMENT(BankHintView)
    QML_UNCREATABLE("Read it from BankHintsView.first")
};

struct BankRowViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::BankRowView)
    QML_NAMED_ELEMENT(BankRowView)
    QML_UNCREATABLE("Read it from BankSearchView.at")
};

struct BankAccountViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::BankAccountView)
    QML_NAMED_ELEMENT(BankAccountView)
    QML_UNCREATABLE("Read it from BankAccountListView.at")
};

struct BankAccountListViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::BankAccountListView)
    QML_NAMED_ELEMENT(BankAccountListView)
    QML_UNCREATABLE("Read it from ZaloClient.bankAccountList")
};

struct BusinessProfileViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::BusinessProfileView)
    QML_NAMED_ELEMENT(BusinessProfileView)
    QML_UNCREATABLE("Read it from ZaloClient.business.profileView")
};

struct BusinessCatalogViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::BusinessCatalogView)
    QML_NAMED_ELEMENT(BusinessCatalogView)
    QML_UNCREATABLE("Read it from ZaloClient.business.catalogs")
};

struct BusinessProductViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::BusinessProductView)
    QML_NAMED_ELEMENT(BusinessProductView)
    QML_UNCREATABLE("Read it from ZaloClient.business.products")
};

struct BusinessAutoReplyViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::BusinessAutoReplyView)
    QML_NAMED_ELEMENT(BusinessAutoReplyView)
    QML_UNCREATABLE("Read it from ZaloClient.business.autoReplies")
};

struct SocialMemberViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::SocialMemberView)
    QML_NAMED_ELEMENT(SocialMemberView)
    QML_UNCREATABLE("Read it from ZaloClient.social lists")
};

struct SocialUserViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::SocialUserView)
    QML_NAMED_ELEMENT(SocialUserView)
};

struct GroupInviteViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::GroupInviteView)
    QML_NAMED_ELEMENT(GroupInviteView)
    QML_UNCREATABLE("Read it from ZaloClient.social.groupInvites")
};

struct ForwardTargetViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ForwardTargetView)
    QML_NAMED_ELEMENT(ForwardTargetView)
    QML_UNCREATABLE("Read it from ZaloClient.social.forwardTargets")
};

struct GroupPreviewViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::GroupPreviewView)
    QML_NAMED_ELEMENT(GroupPreviewView)
    QML_UNCREATABLE("Read it from ZaloClient.social.groupPreview")
};

struct GroupSettingsViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::GroupSettingsView)
    QML_NAMED_ELEMENT(GroupSettingsView)
    QML_UNCREATABLE("Read it from ZaloClient.social.groupSettings")
};

struct IdSetForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::IdSet)
    QML_NAMED_ELEMENT(IdSet)
};

struct MemberRosterForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::MemberRoster)
    QML_NAMED_ELEMENT(MemberRoster)
};

struct SocialViewsForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::SocialViews)
    QML_ANONYMOUS
};

struct EmojiRowListForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::EmojiRowList)
    QML_NAMED_ELEMENT(EmojiRowList)
};

struct EmojiRowViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::EmojiRowView)
    QML_NAMED_ELEMENT(EmojiRowView)
    QML_UNCREATABLE("Read it from EmojiRowList.rows")
};

struct EmojiCellViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::EmojiCellView)
    QML_NAMED_ELEMENT(EmojiCellView)
    QML_UNCREATABLE("Read it from EmojiRowView.cells")
};

struct StickerCategoryListForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::StickerCategoryList)
    QML_NAMED_ELEMENT(StickerCategoryList)
};

struct StickerCategoryViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::StickerCategoryView)
    QML_NAMED_ELEMENT(StickerCategoryView)
    QML_UNCREATABLE("Read it from StickerCategoryList.categories")
};

struct StickerInfoViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::StickerInfoView)
    QML_NAMED_ELEMENT(StickerInfoView)
};

struct ImageViewerEntriesForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ImageViewerEntries)
    QML_NAMED_ELEMENT(ImageViewerEntries)
};

struct ImageViewerEntryForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ImageViewerEntry)
    QML_NAMED_ELEMENT(ImageViewerEntry)
    QML_UNCREATABLE("Read it from ImageViewerEntries.items")
};

struct AvatarCompositeViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::AvatarCompositeView)
    QML_NAMED_ELEMENT(AvatarCompositeView)
};

struct AvatarMemberViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::AvatarMemberView)
    QML_NAMED_ELEMENT(AvatarMemberView)
    QML_UNCREATABLE("Read it from AvatarCompositeView.cells")
};

struct AnnotationStrokesForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::AnnotationStrokes)
    QML_NAMED_ELEMENT(AnnotationStrokes)
};

struct AnnotationStrokeForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::AnnotationStroke)
    QML_NAMED_ELEMENT(AnnotationStroke)
    QML_UNCREATABLE("Read it from AnnotationStrokes.at()")
};

struct PinImageViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::PinImageView)
    QML_NAMED_ELEMENT(PinImageView)
    QML_UNCREATABLE("Read it from PinDetailView.images")
};

struct PinDetailViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::PinDetailView)
    QML_NAMED_ELEMENT(PinDetailView)
    QML_UNCREATABLE("Use ZaloClient.pinDetailView")
};

struct ReminderDetailViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ReminderDetailView)
    QML_NAMED_ELEMENT(ReminderDetailView)
    QML_UNCREATABLE("Use ZaloClient.reminderDetail")
};

struct ReactionGroupViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ReactionGroupView)
    QML_NAMED_ELEMENT(ReactionGroupView)
    QML_UNCREATABLE("Read it from ReactionDetailView.tabs")
};

struct ReactionPersonViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ReactionPersonView)
    QML_NAMED_ELEMENT(ReactionPersonView)
    QML_UNCREATABLE("Read it from ReactionDetailView.shownPeople")
};

struct ReactionDetailViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ReactionDetailView)
    QML_NAMED_ELEMENT(ReactionDetailView)
    QML_UNCREATABLE("Use ZaloClient.reactionDetailView")
};

struct FileStateViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::FileStateView)
    QML_NAMED_ELEMENT(FileStateView)
    QML_UNCREATABLE("Use ZaloClient.fileStateView")
};

struct MessageExtraViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::MessageExtraView)
    QML_NAMED_ELEMENT(MessageExtraView)
};
struct MediaRunViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::MediaRunView)
    QML_NAMED_ELEMENT(MediaRunView)
};
struct MediaRunLayoutBoxForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::MediaRunLayoutBox)
    QML_NAMED_ELEMENT(MediaRunLayoutBox)
};
struct MediaTileViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::MediaTileView)
    QML_NAMED_ELEMENT(MediaTileView)
};
struct StickerEntryViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::StickerEntryView)
    QML_NAMED_ELEMENT(StickerEntryView)
    QML_UNCREATABLE("Read it from MessageExtraView.stickerViews or MediaRunView.tiles")
};
struct ChatComposerViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ChatComposerView)
    QML_NAMED_ELEMENT(ChatComposerView)
};
struct ChatScrollPolicyForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ChatScrollPolicy)
    QML_NAMED_ELEMENT(ChatScrollPolicy)
};
struct DraftAttachmentModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::DraftAttachmentModel)
    QML_NAMED_ELEMENT(DraftAttachmentModel)
};

struct ContactModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::ContactModel)
    QML_ANONYMOUS
};

struct ConversationModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::ConversationModel)
    QML_ANONYMOUS
};

struct NotificationCenterModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::NotificationCenterModel)
    QML_ANONYMOUS
};

struct EmojiCatalogForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::EmojiCatalog)
    QML_ANONYMOUS
};

struct MessageModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::MessageModel)
    QML_ANONYMOUS
};

struct MessageKindsForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::MessageKinds)
    QML_NAMED_ELEMENT(MessageKinds)
    QML_UNCREATABLE("Read the enum values directly")
};

struct MessageSearchModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::MessageSearchModel)
    QML_ANONYMOUS
};

struct CloudItemsModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::CloudItemsModel)
    QML_ANONYMOUS
};

struct PinTopicViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::PinTopicView)
    QML_NAMED_ELEMENT(PinTopicView)
};

struct MessageMenuInfoViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::MessageMenuInfoView)
    QML_NAMED_ELEMENT(MessageMenuInfoView)
};

struct ConversationSwitchViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ConversationSwitchView)
    QML_NAMED_ELEMENT(ConversationSwitchView)
};

struct MessageMenuMessageViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::MessageMenuMessageView)
    QML_NAMED_ELEMENT(MessageMenuMessageView)
};

struct ChatItemViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ChatItemView)
    QML_NAMED_ELEMENT(ChatItemView)
};

struct QuickMessageViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::QuickMessageView)
    QML_NAMED_ELEMENT(QuickMessageView)
};

struct ReactionOptionViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ReactionOptionView)
    QML_NAMED_ELEMENT(ReactionOptionView)
};

struct ScheduledMessageViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ScheduledMessageView)
    QML_NAMED_ELEMENT(ScheduledMessageView)
};

struct FormatStateViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::FormatStateView)
    QML_NAMED_ELEMENT(FormatStateView)
};

struct MemberViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::MemberView)
    QML_NAMED_ELEMENT(MemberView)
};

struct SharedMediaViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::SharedMediaView)
    QML_NAMED_ELEMENT(SharedMediaView)
};

struct SharedLinkViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::SharedLinkView)
    QML_NAMED_ELEMENT(SharedLinkView)
};

struct CloudSummaryViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::CloudSummaryView)
    QML_NAMED_ELEMENT(CloudSummaryView)
};

struct CloudItemViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::CloudItemView)
    QML_NAMED_ELEMENT(CloudItemView)
};

struct PollRefViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::PollRefView)
    QML_NAMED_ELEMENT(PollRefView)
};

struct VariantRowModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::VariantRowModel)
    QML_NAMED_ELEMENT(VariantRowModel)
};

struct RichComposerForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::RichComposer)
    QML_ANONYMOUS
};

struct ChatControllerForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ChatController)
    QML_ANONYMOUS
};

struct MessageSchedulerForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Network::MessageScheduler)
    QML_ANONYMOUS
};

struct SendDelayForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Network::SendDelay)
    QML_ANONYMOUS
};

struct AppLockForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::AppLock)
    QML_ANONYMOUS
};

struct ShortcutMapForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::ShortcutMap)
    QML_ANONYMOUS
};

struct StorageManagerForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::StorageManager)
    QML_ANONYMOUS
};

struct MediaRunCellForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::MediaRunCell)
    QML_VALUE_TYPE(mediaRunCell)
};

struct MediaRunLayoutForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::MediaRunLayout)
    QML_VALUE_TYPE(mediaRunLayout)
};

struct PictureTextForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Ocr::PictureText)
    QML_NAMED_ELEMENT(PictureText)
};

struct PictureBoxForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Ocr::PictureBox)
    QML_VALUE_TYPE(pictureBox)
};

struct PictureCellForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Ocr::PictureCell)
    QML_VALUE_TYPE(pictureCell)
};

struct PictureTableForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Ocr::PictureTable)
    QML_VALUE_TYPE(pictureTable)
};

struct SelectionSetForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::SelectionSet)
    QML_NAMED_ELEMENT(SelectionSet)
};

struct ConversationSharedModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::ConversationSharedModel)
    QML_NAMED_ELEMENT(ConversationSharedModel)
};

struct ConversationSharedFilterModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Models::ConversationSharedFilterModel)
    QML_NAMED_ELEMENT(ConversationSharedFilterModel)
};

struct NameFilterProxyModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::NameFilterProxyModel)
    QML_NAMED_ELEMENT(NameFilterProxyModel)
};

struct RowLimitProxyModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::RowLimitProxyModel)
    QML_NAMED_ELEMENT(RowLimitProxyModel)
};

struct LabelCandidateModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::LabelCandidateModel)
    QML_NAMED_ELEMENT(LabelCandidateModel)
};

struct GroupInviteModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::GroupInviteModel)
    QML_NAMED_ELEMENT(GroupInviteModel)
};

struct LocalPeopleModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::LocalPeopleModel)
    QML_NAMED_ELEMENT(LocalPeopleModel)
};

struct ProfileGroupModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ProfileGroupModel)
    QML_NAMED_ELEMENT(ProfileGroupModel)
};

struct AvatarHistoryModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::AvatarHistoryModel)
    QML_NAMED_ELEMENT(AvatarHistoryModel)
};

struct GifGridModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::GifGridModel)
    QML_NAMED_ELEMENT(GifGridModel)
};

struct StickerGridModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::StickerGridModel)
    QML_NAMED_ELEMENT(StickerGridModel)
};

struct KikiChatModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::KikiChatModel)
    QML_NAMED_ELEMENT(KikiChatModel)
};

struct ChatSearchHitModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Views::ChatSearchHitModel)
    QML_NAMED_ELEMENT(ChatSearchHitModel)
};

struct PdfDocumentForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Pdf::PdfDocument)
    QML_NAMED_ELEMENT(PdfDocument)
};

struct PdfViewForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Pdf::PdfView)
    QML_NAMED_ELEMENT(PdfView)
};

struct PopupNotificationsSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platform::PopupNotifications)
    QML_NAMED_ELEMENT(PopupNotifications)
    QML_SINGLETON
public:
    static Zalos::Core::Platform::PopupNotifications* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platform::PopupNotifications>();
    }
};

struct AiAssistantSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Ai::AiAssistantController)
    QML_NAMED_ELEMENT(AiAssistant)
    QML_SINGLETON
public:
    static Zalos::Core::Ai::AiAssistantController* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Ai::AiAssistantController>();
    }
};

struct SemanticSearchSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Search::SemanticSearchEngine)
    QML_NAMED_ELEMENT(SemanticSearch)
    QML_SINGLETON
public:
    static Zalos::Core::Search::SemanticSearchEngine* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Search::SemanticSearchEngine>();
    }
};

struct McpServerSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Mcp::McpServerController)
    QML_NAMED_ELEMENT(McpServer)
    QML_SINGLETON
public:
    static Zalos::Core::Mcp::McpServerController* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Mcp::McpServerController>();
    }
};

struct MessengerConversationModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platforms::MessengerConversationModel)
    QML_NAMED_ELEMENT(MessengerConversationModel)
};

struct MessengerMessageModelForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platforms::MessengerMessageModel)
    QML_NAMED_ELEMENT(MessengerMessageModel)
};

struct IMessengerAdapterForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platforms::IMessengerAdapter)
    QML_NAMED_ELEMENT(IMessengerAdapter)
    QML_UNCREATABLE("Managed by PlatformManager")
};

struct TelegramAdapterForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platforms::TelegramAdapter)
    QML_NAMED_ELEMENT(TelegramAdapter)
    QML_UNCREATABLE("Managed by PlatformManager")
};

struct SidecarMessengerAdapterForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platforms::SidecarMessengerAdapter)
    QML_NAMED_ELEMENT(SidecarMessengerAdapter)
    QML_UNCREATABLE("Managed by PlatformManager")
};

struct TeamsAdapterForeign {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platforms::TeamsAdapter)
    QML_NAMED_ELEMENT(TeamsAdapter)
    QML_UNCREATABLE("Managed by PlatformManager")
};

struct PlatformManagerSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Platforms::PlatformManager)
    QML_NAMED_ELEMENT(PlatformManager)
    QML_SINGLETON
public:
    static Zalos::Core::Platforms::PlatformManager* create(QQmlEngine*, QJSEngine*) {
        return existingInstance<Zalos::Core::Platforms::PlatformManager>();
    }
};

struct PdfOpenerSingleton {
    Q_GADGET
    QML_FOREIGN(Zalos::Core::Pdf::PdfOpener)
    QML_NAMED_ELEMENT(PdfOpener)
    QML_SINGLETON
public:
    static Zalos::Core::Pdf::PdfOpener* create(QQmlEngine*, QJSEngine*) { return new Zalos::Core::Pdf::PdfOpener; }
};

}
