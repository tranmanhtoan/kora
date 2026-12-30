#!/usr/bin/env node
/**
 * Noza Desktop JSON-RPC 2.0 Sidecar Bridge for LINE (@evex-dev/linejs)
 * Speaks newline-delimited JSON-RPC 2.0 over stdin/stdout.
 */

import fs from "node:fs";
import fsp from "node:fs/promises";
import path from "node:path";
import readline from "node:readline";
import { loginWithQR, loginWithAuthToken } from "@evex-dev/linejs";
import { FileStorage } from "@evex-dev/linejs/storage";

const MAX_ATTACHMENT_BYTES = 50 * 1024 * 1024; // 50 MB

function parseDataDir() {
  const idx = process.argv.indexOf("--data-dir");
  if (idx >= 0 && process.argv[idx + 1]) {
    return path.resolve(process.argv[idx + 1]);
  }
  return path.resolve(process.cwd(), ".noza-line-data");
}

let dataDir = parseDataDir();
let client = null;
let myProfile = null;
let listenAbort = null;
let connecting = false;
let sessionGen = 0;

const conversations = new Map(); // id -> NormalizedConversation
const messagesByConv = new Map(); // convId -> NormalizedMessage[]
const userNames = new Map(); // mid -> displayName
const failedUserMids = new Set(); // mids we already tried and failed to resolve

function isRawLineMid(val) {
  return typeof val === "string" && /^[ucr][0-9a-f]{32}$/i.test(val.trim());
}

function ensureDir(dir) {
  fs.mkdirSync(dir, { recursive: true });
}

function sendJson(obj) {
  process.stdout.write(JSON.stringify(obj) + "\n");
}

function emitEvent(method, params = {}) {
  sendJson({ jsonrpc: "2.0", method, params });
}

function replyOk(id, result = {}) {
  sendJson({ jsonrpc: "2.0", id, result });
}

function replyErr(id, message, code = -32000) {
  sendJson({ jsonrpc: "2.0", id, error: { code, message: String(message || "Unknown error") } });
}

function authFilePath() {
  return path.join(dataDir, "line-auth.json");
}

function storageFilePath() {
  return path.join(dataDir, "line-storage.json");
}

function safeAccountKey(mid) {
  return String(mid || "default").replace(/[^a-zA-Z0-9_-]/g, "_");
}

function cacheFilePath(accountMid = myProfile?.mid) {
  if (!accountMid) return null;
  return path.join(dataDir, `line-cache-${safeAccountKey(accountMid)}.json`);
}

function readSavedAuthToken() {
  try {
    const raw = fs.readFileSync(authFilePath(), "utf8");
    const parsed = JSON.parse(raw);
    return typeof parsed?.authToken === "string" && parsed.authToken.length > 0 ? parsed.authToken : null;
  } catch {
    return null;
  }
}

function saveAuthToken(token) {
  ensureDir(dataDir);
  const target = authFilePath();
  const tmp = `${target}.tmp`;
  fs.writeFileSync(tmp, JSON.stringify({ authToken: token, savedAt: Date.now() }, null, 2), { mode: 0o600 });
  fs.renameSync(tmp, target);
}

function clearSavedSession() {
  const targets = [authFilePath(), storageFilePath()];
  const cpath = cacheFilePath();
  if (cpath) targets.push(cpath);
  const errors = [];
  for (const f of targets) {
    try {
      if (fs.existsSync(f)) fs.unlinkSync(f);
    } catch (err) {
      errors.push(`${path.basename(f)}: ${err?.message || err}`);
    }
  }
  if (errors.length > 0) {
    throw new Error(`Không thể xóa dữ liệu phiên LINE: ${errors.join("; ")}`);
  }
}

function resetMemoryState() {
  conversations.clear();
  messagesByConv.clear();
  userNames.clear();
  failedUserMids.clear();
}

function loadLocalCache(accountMid) {
  resetMemoryState();
  const target = cacheFilePath(accountMid);
  if (!target) return;
  try {
    const raw = fs.readFileSync(target, "utf8");
    const data = JSON.parse(raw);
    if (data.userNames && typeof data.userNames === "object") {
      for (const [mid, name] of Object.entries(data.userNames)) {
        if (mid && typeof name === "string" && name.trim() && !isRawLineMid(name)) {
          userNames.set(mid, name.trim());
        }
      }
    }
    if (Array.isArray(data.conversations)) {
      for (const c of data.conversations) {
        if (c && c.id) {
          conversations.set(c.id, c);
          if (!c.is_group && c.title && !isRawLineMid(c.title) && !userNames.has(c.id)) {
            userNames.set(c.id, c.title);
          }
        }
      }
    }
    if (data.messages && typeof data.messages === "object") {
      for (const [convId, list] of Object.entries(data.messages)) {
        if (Array.isArray(list)) messagesByConv.set(convId, list);
      }
    }
  } catch {
    // first run for this account
  }
}

let cacheSaveTimer = null;
function flushCacheNow() {
  if (cacheSaveTimer) {
    clearTimeout(cacheSaveTimer);
    cacheSaveTimer = null;
  }
  const target = cacheFilePath();
  if (!target) return;
  try {
    ensureDir(dataDir);
    const messagesObj = {};
    for (const [convId, list] of messagesByConv.entries()) {
      messagesObj[convId] = list.slice(-200);
    }
    const userNamesObj = Object.fromEntries(userNames.entries());
    const tmp = `${target}.tmp`;
    fs.writeFileSync(
      tmp,
      JSON.stringify({
        conversations: Array.from(conversations.values()),
        messages: messagesObj,
        userNames: userNamesObj,
      }),
      { mode: 0o600 },
    );
    fs.renameSync(tmp, target);
  } catch (e) {
    process.stderr.write(`[line-bridge] cache save error: ${e?.message || e}\n`);
  }
}

function scheduleSaveCache() {
  if (cacheSaveTimer) return;
  cacheSaveTimer = setTimeout(() => {
    cacheSaveTimer = null;
    flushCacheNow();
  }, 500);
}

function toTimestampMs(val) {
  if (typeof val === "bigint") {
    const n = Number(val);
    return n > 1e12 ? n : n * 1000;
  }
  const n = Number(val || 0);
  if (!Number.isFinite(n) || n <= 0) return Date.now();
  return n > 1e12 ? n : n * 1000;
}

function extractLineContentText(rawMsg) {
  if (!rawMsg) return "";
  if (typeof rawMsg.text === "string" && rawMsg.text.length > 0) return rawMsg.text;
  const ct = String(rawMsg.contentType || "");
  if (ct === "IMAGE" || ct === "1") return "[Hình ảnh]";
  if (ct === "VIDEO" || ct === "2") return "[Video]";
  if (ct === "AUDIO" || ct === "3") return "[Tin nhắn thoại]";
  if (ct === "STICKER" || ct === "7") return "[Sticker]";
  if (ct === "FILE" || ct === "14") {
    const name = rawMsg.contentMetadata?.FILE_NAME || "";
    return name ? `[Tệp] ${name}` : "[Tệp đính kèm]";
  }
  if (ct === "LOCATION" || ct === "15") return "[Vị trí]";
  if (ct === "CALL" || ct === "6") return "[Cuộc gọi]";
  return ct && ct !== "NONE" && ct !== "0" ? `[${ct}]` : "";
}

function mapLineContentType(rawMsg) {
  const ct = String(rawMsg?.contentType || "");
  if (ct === "IMAGE" || ct === "1") return "image";
  if (ct === "VIDEO" || ct === "2") return "video";
  if (ct === "FILE" || ct === "14") return "file";
  return "text";
}

function conversationIdForMessage(rawMsg) {
  const myMid = myProfile?.mid || "";
  const to = String(rawMsg?.to || "");
  const from = String(rawMsg?.from || "");
  const toType = String(rawMsg?.toType || "");
  if (toType === "GROUP" || toType === "ROOM" || toType === "2" || toType === "1" || to.startsWith("c") || to.startsWith("r")) {
    return to;
  }
  return from === myMid ? to : from;
}

function resolveDisplayNameForMid(mid) {
  if (!mid) return "Người dùng LINE";
  const cached = userNames.get(mid);
  if (cached && !isRawLineMid(cached)) return cached;
  const convTitle = conversations.get(mid)?.title;
  if (convTitle && !isRawLineMid(convTitle)) {
    userNames.set(mid, convTitle);
    return convTitle;
  }
  return "Người dùng LINE";
}

function backfillCachedSenderNames(convId = "") {
  let changed = false;
  const convIds = convId ? [convId] : Array.from(messagesByConv.keys());
  for (const cid of convIds) {
    const list = messagesByConv.get(cid);
    if (!Array.isArray(list)) continue;
    for (const m of list) {
      if (!m || m.is_mine || !m.sender_id) continue;
      const resolved = userNames.get(m.sender_id);
      if (resolved && !isRawLineMid(resolved) && m.sender_name !== resolved) {
        m.sender_name = resolved;
        changed = true;
      } else if (isRawLineMid(m.sender_name)) {
        m.sender_name = "Người dùng LINE";
        changed = true;
      }
    }
  }
  if (changed) scheduleSaveCache();
}

async function resolveUnknownMids(mids, expectedGen) {
  const activeClient = client;
  if (!activeClient || expectedGen !== sessionGen) return;
  const myMid = myProfile?.mid || "";
  const pending = [];
  const seen = new Set();
  for (const raw of mids || []) {
    const mid = String(raw || "").trim();
    if (!mid || mid === myMid || seen.has(mid)) continue;
    if (!mid.startsWith("u")) continue;
    if (userNames.has(mid) || failedUserMids.has(mid)) continue;
    const convTitle = conversations.get(mid)?.title;
    if (convTitle && !isRawLineMid(convTitle)) {
      userNames.set(mid, convTitle);
      continue;
    }
    seen.add(mid);
    pending.push(mid);
  }
  if (pending.length === 0) return;

  const CHUNK_SIZE = 50;
  let anyResolved = false;
  for (let i = 0; i < pending.length; i += CHUNK_SIZE) {
    if (expectedGen !== sessionGen) return;
    const batch = pending.slice(i, i + CHUNK_SIZE);
    let contacts = null;
    try {
      if (activeClient.base?.talk?.getContacts) {
        contacts = await activeClient.base.talk.getContacts({ mids: batch });
      }
    } catch (e) {
      process.stderr.write(`[line-bridge] getContacts batch warning: ${e?.message || e}\n`);
    }
    if (expectedGen !== sessionGen) return;

    const resolvedInBatch = new Set();
    if (Array.isArray(contacts)) {
      for (const c of contacts) {
        const contact = c?.contact || c || {};
        const mid = String(contact.mid || "");
        const name = String(contact.displayNameOverridden || contact.displayName || "").trim();
        if (mid && name && !isRawLineMid(name)) {
          userNames.set(mid, name);
          resolvedInBatch.add(mid);
          anyResolved = true;
        }
      }
    }

    // Fallback single getContact for any unresolved mids in this batch (cap to avoid bursts)
    if (activeClient.base?.talk?.getContact) {
      for (const mid of batch) {
        if (resolvedInBatch.has(mid) || expectedGen !== sessionGen) continue;
        try {
          const c = await activeClient.base.talk.getContact({ mid });
          const contact = c?.contact || c || {};
          const name = String(contact.displayNameOverridden || contact.displayName || "").trim();
          if (name && !isRawLineMid(name)) {
            userNames.set(mid, name);
            resolvedInBatch.add(mid);
            anyResolved = true;
          } else {
            failedUserMids.add(mid);
          }
        } catch {
          failedUserMids.add(mid);
        }
      }
    } else {
      for (const mid of batch) {
        if (!resolvedInBatch.has(mid)) failedUserMids.add(mid);
      }
    }
  }

  if (anyResolved && expectedGen === sessionGen) {
    backfillCachedSenderNames();
    scheduleSaveCache();
  }
}

function normalizeTalkMessage(talkMsg, fallbackConvId = "") {
  const raw = talkMsg?.raw || talkMsg || {};
  const myMid = myProfile?.mid || "";
  const fromId = String(raw.from || talkMsg?.from?.id || "");
  const isMine = Boolean(talkMsg?.isMyMessage) || (myMid !== "" && fromId === myMid);
  const convId = fallbackConvId || conversationIdForMessage(raw);
  const senderName = isMine
    ? myProfile?.displayName || "Bạn"
    : resolveDisplayNameForMid(fromId);
  const text = (typeof talkMsg?.text === "string" && talkMsg.text.length > 0)
    ? talkMsg.text
    : extractLineContentText(raw);

  return {
    id: String(raw.id || `${Date.now()}`),
    conversation_id: convId,
    sender_id: fromId,
    sender_name: senderName,
    text,
    media_url: "",
    file_name: String(raw.contentMetadata?.FILE_NAME || ""),
    reply_to_id: String(raw.relatedMessageId || ""),
    reply_to_sender: "",
    reply_to_text: "",
    message_type: mapLineContentType(raw),
    status: "sent",
    ts: toTimestampMs(raw.createdTime),
    is_mine: isMine,
  };
}

function recordMessageLocal(msg) {
  if (!msg.conversation_id) return;
  const list = messagesByConv.get(msg.conversation_id) || [];
  const existingIdx = list.findIndex((m) => m.id === msg.id);
  if (existingIdx >= 0) {
    list[existingIdx] = msg;
  } else {
    list.push(msg);
    list.sort((a, b) => (a.ts - b.ts) || a.id.localeCompare(b.id));
  }
  messagesByConv.set(msg.conversation_id, list);

  const existingConv = conversations.get(msg.conversation_id) || {
    id: msg.conversation_id,
    title: msg.sender_name || msg.conversation_id,
    subtitle: "LINE",
    last_message: "",
    avatar_url: "",
    last_ts: 0,
    unread_count: 0,
    is_group: msg.conversation_id.startsWith("c") || msg.conversation_id.startsWith("r"),
    is_pinned: false,
    is_muted: false,
    is_online: false,
  };
  if (msg.ts >= (existingConv.last_ts || 0)) {
    existingConv.last_message = msg.text;
    existingConv.last_ts = msg.ts;
  }
  conversations.set(existingConv.id, existingConv);
  scheduleSaveCache();
}

async function syncContactsAndChats(expectedGen) {
  if (!client || expectedGen !== sessionGen) return;

  try {
    const users = await client.fetchUsers();
    if (expectedGen !== sessionGen) return;
    for (const u of users || []) {
      const contact = u?.raw?.contact || u?.raw || {};
      const mid = String(u?.mid || contact.mid || "");
      const name = String(contact.displayNameOverridden || contact.displayName || mid);
      if (!mid) continue;
      userNames.set(mid, name);
      const prev = conversations.get(mid);
      conversations.set(mid, {
        id: mid,
        title: name,
        subtitle: contact.statusMessage || "LINE",
        last_message: prev?.last_message || "",
        avatar_url: contact.picturePath ? `https://obs.line-scdn.net${contact.picturePath}/preview` : (prev?.avatar_url || ""),
        last_ts: prev?.last_ts || 0,
        unread_count: prev?.unread_count || 0,
        is_group: false,
        is_pinned: Boolean(prev?.is_pinned),
        is_muted: Boolean(prev?.is_muted),
        is_online: false,
      });
    }
  } catch (e) {
    process.stderr.write(`[line-bridge] fetchUsers warning: ${e?.message || e}\n`);
  }

  try {
    const chats = await client.fetchJoinedChats();
    if (expectedGen !== sessionGen) return;
    for (const ch of chats || []) {
      const mid = String(ch?.mid || ch?.raw?.chatMid || "");
      if (!mid) continue;
      const name = String(ch?.name || ch?.raw?.chatName || mid);
      const prev = conversations.get(mid);
      conversations.set(mid, {
        id: mid,
        title: name,
        subtitle: "Nhóm LINE",
        last_message: prev?.last_message || "",
        avatar_url: ch?.raw?.picturePath ? `https://obs.line-scdn.net${ch.raw.picturePath}/preview` : (prev?.avatar_url || ""),
        last_ts: prev?.last_ts || toTimestampMs(ch?.raw?.createdTime),
        unread_count: prev?.unread_count || 0,
        is_group: true,
        is_pinned: Boolean(prev?.is_pinned),
        is_muted: Boolean(prev?.is_muted),
        is_online: false,
      });
    }
  } catch (e) {
    process.stderr.write(`[line-bridge] fetchJoinedChats warning: ${e?.message || e}\n`);
  }

  if (expectedGen !== sessionGen) return;
  scheduleSaveCache();
  emitEvent("conversations.sync", { conversations: Array.from(conversations.values()) });
}

function attachClientListeners(activeClient, expectedGen) {
  listenAbort = new AbortController();
  if (activeClient.base?.on) {
    activeClient.base.on("update:authtoken", (nextToken) => {
      if (expectedGen !== sessionGen || !nextToken) return;
      try {
        saveAuthToken(String(nextToken));
      } catch (e) {
        process.stderr.write(`[line-bridge] save refreshed token failed: ${e?.message || e}\n`);
      }
    });
  }
  activeClient.on("message", async (talkMsg) => {
    if (expectedGen !== sessionGen) return;
    try {
      const raw = talkMsg?.raw || talkMsg || {};
      const fromId = String(raw.from || talkMsg?.from?.id || "");
      if (fromId && fromId !== (myProfile?.mid || "") && !userNames.has(fromId)) {
        await resolveUnknownMids([fromId], expectedGen);
        if (expectedGen !== sessionGen) return;
      }
      const normalized = normalizeTalkMessage(talkMsg);
      recordMessageLocal(normalized);
      emitEvent("message.new", {
        ...normalized,
        conversation_title: conversations.get(normalized.conversation_id)?.title || normalized.sender_name,
      });
    } catch (e) {
      process.stderr.write(`[line-bridge] incoming message parse error: ${e?.message || e}\n`);
    }
  });
  activeClient.listen({ talk: true, square: false, signal: listenAbort.signal });
}

async function handleConnect(params) {
  if (params?.data_dir) {
    dataDir = path.resolve(String(params.data_dir));
  }
  ensureDir(dataDir);

  if (client && myProfile) {
    emitEvent("state.changed", {
      state: "connected",
      account_name: myProfile.displayName || "LINE",
      account_handle: myProfile.userid ? `@${myProfile.userid}` : "",
      message: "Đã kết nối LINE",
    });
    return { ok: true };
  }
  if (connecting) return { ok: true };
  connecting = true;

  const myGen = ++sessionGen;
  resetMemoryState();
  myProfile = null;

  const device = process.platform === "darwin" ? "DESKTOPMAC" : "DESKTOPWIN";
  const storage = new FileStorage(storageFilePath());
  const initOpts = { device, storage, legy: { encrypted: false } };
  const savedToken = readSavedAuthToken();

  try {
    let nextClient = null;
    if (savedToken) {
      try {
        nextClient = await loginWithAuthToken(savedToken, initOpts);
      } catch (tokenErr) {
        process.stderr.write(`[line-bridge] saved token invalid, falling back to QR: ${tokenErr?.message || tokenErr}\n`);
        nextClient = null;
      }
      if (myGen !== sessionGen) return { cancelled: true };
    }

    if (!nextClient) {
      nextClient = await loginWithQR(
        {
          onReceiveQRUrl(url) {
            if (myGen !== sessionGen) return;
            emitEvent("auth.qr", {
              code: url,
              prompt: "Mở ứng dụng LINE trên điện thoại → Quét mã QR này để đăng nhập.",
            });
          },
          onPincodeRequest(pin) {
            if (myGen !== sessionGen) return;
            emitEvent("auth.pin", {
              pin: String(pin),
              prompt: `Nhập mã PIN ${pin} trên ứng dụng LINE điện thoại để hoàn tất xác thực.`,
            });
          },
        },
        initOpts,
      );
      if (myGen !== sessionGen) return { cancelled: true };
    }

    const profile = await nextClient.getMyProfile();
    if (myGen !== sessionGen) return { cancelled: true };

    client = nextClient;
    myProfile = profile;
    if (client.authToken) {
      saveAuthToken(client.authToken);
    }

    // Load only this verified account's local cache after authentication succeeds
    loadLocalCache(myProfile?.mid);
    attachClientListeners(client, myGen);

    emitEvent("state.changed", {
      state: "connected",
      account_name: myProfile?.displayName || "LINE User",
      account_handle: myProfile?.userid ? `@${myProfile.userid}` : "",
      message: "Đã kết nối LINE",
    });

    void syncContactsAndChats(myGen);
    return { ok: true };
  } catch (err) {
    if (myGen === sessionGen) {
      client = null;
      myProfile = null;
      const msg = err?.message || String(err);
      emitEvent("state.changed", { state: "error", message: `Lỗi đăng nhập LINE: ${msg}` });
    }
    throw err;
  } finally {
    if (myGen === sessionGen) {
      connecting = false;
    }
  }
}

function handleDisconnect() {
  sessionGen += 1;
  connecting = false;
  flushCacheNow();
  if (listenAbort) {
    listenAbort.abort();
    listenAbort = null;
  }
  client = null;
  myProfile = null;
  resetMemoryState();
  emitEvent("state.changed", { state: "disconnected", message: "Đã ngắt kết nối LINE" });
  return { ok: true };
}

function handleLogout() {
  sessionGen += 1;
  connecting = false;
  if (cacheSaveTimer) {
    clearTimeout(cacheSaveTimer);
    cacheSaveTimer = null;
  }
  if (listenAbort) {
    listenAbort.abort();
    listenAbort = null;
  }
  client = null;
  clearSavedSession();
  myProfile = null;
  resetMemoryState();
  emitEvent("state.changed", { state: "disconnected", message: "Đã đăng xuất LINE" });
  return { ok: true };
}

async function handleGetMessages(params) {
  const convId = String(params?.conversation_id || "");
  const limit = Number(params?.limit || 40);
  const beforeId = String(params?.before_id || "");
  if (!convId) return { messages: [] };

  const activeClient = client;
  const expectedGen = sessionGen;
  if (activeClient && !beforeId) {
    try {
      if (convId.startsWith("c") || convId.startsWith("r")) {
        const chat = await activeClient.getChat(convId);
        const fetched = await chat.fetchMessages(limit);
        if (expectedGen !== sessionGen) return { messages: [] };
        for (const tm of fetched || []) {
          recordMessageLocal(normalizeTalkMessage(tm, convId));
        }
      } else if (activeClient.base?.talk?.getRecentMessagesV2) {
        const rawList = await activeClient.base.talk.getRecentMessagesV2({ to: convId, messagesCount: limit });
        if (expectedGen !== sessionGen) return { messages: [] };
        for (const rawMsg of rawList || []) {
          recordMessageLocal(normalizeTalkMessage({ raw: rawMsg }, convId));
        }
      }
    } catch (e) {
      process.stderr.write(`[line-bridge] fetch history warning (${convId}): ${e?.message || e}\n`);
    }
  } else if (activeClient && beforeId && activeClient.base?.talk?.getPreviousMessagesV2WithRequest) {
    try {
      const older = await activeClient.base.talk.getPreviousMessagesV2WithRequest({
        messageBoxId: convId,
        endMessageId: { messageId: beforeId },
        messagesCount: limit,
      });
      if (expectedGen !== sessionGen) return { messages: [] };
      for (const rawMsg of older || []) {
        recordMessageLocal(normalizeTalkMessage({ raw: rawMsg }, convId));
      }
    } catch (e) {
      process.stderr.write(`[line-bridge] older history warning (${convId}): ${e?.message || e}\n`);
    }
  }

  if (expectedGen !== sessionGen) return { messages: [] };

  const all = messagesByConv.get(convId) || [];
  const unknownMids = [];
  for (const m of all) {
    if (!m.is_mine && m.sender_id && (!userNames.has(m.sender_id) || isRawLineMid(m.sender_name))) {
      unknownMids.push(m.sender_id);
    }
  }
  if (unknownMids.length > 0) {
    await resolveUnknownMids(unknownMids, expectedGen);
    if (expectedGen !== sessionGen) return { messages: [] };
  }
  backfillCachedSenderNames(convId);

  if (beforeId) {
    const idx = all.findIndex((m) => m.id === beforeId);
    if (idx > 0) {
      return { messages: all.slice(Math.max(0, idx - limit), idx) };
    }
    return { messages: [] };
  }
  return { messages: all.slice(-limit) };
}

async function handleSendMessage(params) {
  const activeClient = client;
  const expectedGen = sessionGen;
  if (!activeClient) throw new Error("LINE client chưa kết nối");
  const convId = String(params?.conversation_id || "");
  const text = String(params?.text || "").trim();
  const replyToId = String(params?.reply_to_id || "");
  if (!convId || !text) throw new Error("Thiếu conversation_id hoặc nội dung tin nhắn");

  let sentMsg = null;
  if (convId.startsWith("c") || convId.startsWith("r")) {
    const chat = await activeClient.getChat(convId);
    sentMsg = await chat.sendMessage({
      text,
      ...(replyToId ? { relatedMessageId: replyToId } : {}),
    });
  } else {
    const raw = await activeClient.base.talk.sendMessage({
      to: convId,
      text,
      ...(replyToId ? { relatedMessageId: replyToId } : {}),
    });
    sentMsg = { raw, text, isMyMessage: true };
  }
  if (expectedGen !== sessionGen) throw new Error("Phiên LINE đã thay đổi");

  const normalized = normalizeTalkMessage(sentMsg, convId);
  if (!normalized.text) normalized.text = text;
  normalized.is_mine = true;
  if (replyToId) normalized.reply_to_id = replyToId;
  recordMessageLocal(normalized);
  return { message: normalized };
}

async function handleSendAttachment(params) {
  if (!client) throw new Error("LINE client chưa kết nối");
  const convId = String(params?.conversation_id || "");
  const filePath = String(params?.file_path || "");
  const caption = String(params?.caption || "").trim();
  if (!convId || !filePath) throw new Error("Thiếu conversation_id hoặc đường dẫn tệp");

  const st = await fsp.stat(filePath);
  if (!st.isFile()) throw new Error("Đường dẫn đính kèm phải là tệp hợp lệ");
  if (st.size > MAX_ATTACHMENT_BYTES) {
    throw new Error("Tệp đính kèm vượt quá giới hạn 50 MB");
  }

  const fileName = path.basename(filePath);
  const ext = path.extname(fileName).toLowerCase();
  const data = await fsp.readFile(filePath);
  const isImage = [".jpg", ".jpeg", ".png", ".webp", ".gif"].includes(ext);
  const isVideo = [".mp4", ".mov", ".mkv", ".webm"].includes(ext);
  const obsType = isImage ? "image" : (isVideo ? "video" : "file");

  if (!client.base?.obs?.uploadObjTalk) {
    throw new Error("Phiên bản @evex-dev/linejs hiện tại không hỗ trợ uploadObjTalk");
  }

  await client.base.obs.uploadObjTalk(convId, obsType, new Blob([data]), fileName);

  let captionWarning = "";
  if (caption) {
    try {
      await handleSendMessage({ conversation_id: convId, text: caption });
    } catch (capErr) {
      captionWarning = capErr?.message || String(capErr);
      process.stderr.write(`[line-bridge] caption after upload failed: ${captionWarning}\n`);
    }
  }

  const synthetic = {
    id: `att_${Date.now()}`,
    conversation_id: convId,
    sender_id: myProfile?.mid || "",
    sender_name: myProfile?.displayName || "Bạn",
    text: caption || (isImage ? "[Hình ảnh]" : `[Tệp] ${fileName}`),
    media_url: isImage ? filePath : "",
    file_name: fileName,
    reply_to_id: "",
    reply_to_sender: "",
    reply_to_text: "",
    message_type: isImage ? "image" : (isVideo ? "video" : "file"),
    status: "sent",
    ts: Date.now(),
    is_mine: true,
  };
  recordMessageLocal(synthetic);
  return captionWarning ? { message: synthetic, caption_warning: captionWarning } : { message: synthetic };
}

async function handleMarkRead(params) {
  if (!client) return { ok: false, reason: "disconnected" };
  const convId = String(params?.conversation_id || "");
  const msgId = String(params?.message_id || "");
  if (!convId || !msgId) return { ok: false, reason: "missing_params" };
  if (!client.base?.talk?.sendChatChecked) return { ok: false, reason: "unsupported" };
  try {
    await client.base.talk.sendChatChecked({ chatMid: convId, lastMessageId: msgId });
    return { ok: true };
  } catch (err) {
    process.stderr.write(`[line-bridge] mark_read failed: ${err?.message || err}\n`);
    return { ok: false, reason: err?.message || String(err) };
  }
}

async function dispatch(req) {
  const id = req.id;
  const method = req.method;
  const params = req.params || {};

  try {
    let result = {};
    switch (method) {
      case "ping":
        result = { pong: true, engine: "@evex-dev/linejs" };
        break;
      case "connect":
      case "request_qr":
        void handleConnect(params).catch((e) => {
          process.stderr.write(`[line-bridge] connect failed: ${e?.message || e}\n`);
        });
        result = { started: true };
        break;
      case "disconnect":
        result = handleDisconnect();
        break;
      case "logout":
        result = handleLogout();
        break;
      case "list_conversations":
        if (client && conversations.size === 0) await syncContactsAndChats(sessionGen);
        result = { conversations: Array.from(conversations.values()) };
        break;
      case "get_messages":
        result = await handleGetMessages(params);
        break;
      case "send_message":
        result = await handleSendMessage(params);
        break;
      case "send_attachment":
        result = await handleSendAttachment(params);
        break;
      case "mark_read":
        result = await handleMarkRead(params);
        break;
      default:
        if (id !== undefined) replyErr(id, `Unknown method: ${method}`, -32601);
        return;
    }
    if (id !== undefined) replyOk(id, result);
  } catch (err) {
    if (id !== undefined) replyErr(id, err?.message || String(err));
  }
}

const rl = readline.createInterface({ input: process.stdin, crlfDelay: Infinity });
rl.on("line", (line) => {
  const trimmed = line.trim();
  if (!trimmed) return;
  try {
    const req = JSON.parse(trimmed);
    void dispatch(req);
  } catch (e) {
    process.stderr.write(`[line-bridge] invalid JSON input: ${e?.message || e}\n`);
  }
});

rl.on("close", () => {
  handleDisconnect();
  process.exit(0);
});
