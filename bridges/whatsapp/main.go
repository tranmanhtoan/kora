package main

import (
	"bufio"
	"context"
	"database/sql"
	"encoding/json"
	"flag"
	"fmt"
	"mime"
	"net/http"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"sync"
	"time"

	"go.mau.fi/whatsmeow"
	"go.mau.fi/whatsmeow/proto/waE2E"
	"go.mau.fi/whatsmeow/store/sqlstore"
	"go.mau.fi/whatsmeow/types"
	"go.mau.fi/whatsmeow/types/events"
	waLog "go.mau.fi/whatsmeow/util/log"
	"google.golang.org/protobuf/proto"
	_ "modernc.org/sqlite"
)

type rpcRequest struct {
	JSONRPC string          `json:"jsonrpc"`
	ID      json.RawMessage `json:"id,omitempty"`
	Method  string          `json:"method"`
	Params  json.RawMessage `json:"params,omitempty"`
}

type rpcError struct {
	Code    int    `json:"code"`
	Message string `json:"message"`
}

type rpcResponse struct {
	JSONRPC string          `json:"jsonrpc"`
	ID      json.RawMessage `json:"id,omitempty"`
	Result  any             `json:"result,omitempty"`
	Error   *rpcError       `json:"error,omitempty"`
}

type rpcEvent struct {
	JSONRPC string `json:"jsonrpc"`
	Method  string `json:"method"`
	Params  any    `json:"params"`
}

type convRecord struct {
	ID          string `json:"id"`
	Title       string `json:"title"`
	Subtitle    string `json:"subtitle"`
	LastMessage string `json:"last_message"`
	AvatarURL   string `json:"avatar_url"`
	LastTs      int64  `json:"last_ts"`
	UnreadCount int    `json:"unread_count"`
	IsGroup     bool   `json:"is_group"`
	IsPinned    bool   `json:"is_pinned"`
	IsMuted     bool   `json:"is_muted"`
	IsOnline    bool   `json:"is_online"`
}

type msgRecord struct {
	ID             string `json:"id"`
	ConversationID string `json:"conversation_id"`
	SenderID       string `json:"sender_id"`
	SenderName     string `json:"sender_name"`
	Text           string `json:"text"`
	MediaURL       string `json:"media_url"`
	FileName       string `json:"file_name"`
	ReplyToID      string `json:"reply_to_id"`
	ReplyToSender  string `json:"reply_to_sender"`
	ReplyToText    string `json:"reply_to_text"`
	MessageType    string `json:"message_type"`
	Status         string `json:"status"`
	Ts             int64  `json:"ts"`
	IsMine         bool   `json:"is_mine"`
}

type bridgeServer struct {
	dataDir   string
	writeMu   sync.Mutex
	mu        sync.Mutex
	container *sqlstore.Container
	client    *whatsmeow.Client
	cacheDB   *sql.DB
	ctx       context.Context
	cancel    context.CancelFunc
	names     map[string]string
}

func newBridgeServer(dataDir string) *bridgeServer {
	ctx, cancel := context.WithCancel(context.Background())
	return &bridgeServer{
		dataDir: dataDir,
		ctx:     ctx,
		cancel:  cancel,
		names:   make(map[string]string),
	}
}

func (b *bridgeServer) sendJSON(v any) {
	raw, err := json.Marshal(v)
	if err != nil {
		return
	}
	b.writeMu.Lock()
	defer b.writeMu.Unlock()
	_, _ = os.Stdout.Write(append(raw, '\n'))
}

func (b *bridgeServer) emitEvent(method string, params any) {
	b.sendJSON(rpcEvent{JSONRPC: "2.0", Method: method, Params: params})
}

func (b *bridgeServer) replyOK(id json.RawMessage, result any) {
	if len(id) == 0 {
		return
	}
	b.sendJSON(rpcResponse{JSONRPC: "2.0", ID: id, Result: result})
}

func (b *bridgeServer) replyErr(id json.RawMessage, code int, msg string) {
	if len(id) == 0 {
		return
	}
	b.sendJSON(rpcResponse{JSONRPC: "2.0", ID: id, Error: &rpcError{Code: code, Message: msg}})
}

func (b *bridgeServer) ensureCacheDB() error {
	if b.cacheDB != nil {
		return nil
	}
	if err := os.MkdirAll(b.dataDir, 0o700); err != nil {
		return err
	}
	dbPath := filepath.Join(b.dataDir, "noza_wa_cache.db")
	db, err := sql.Open("sqlite", "file:"+dbPath+"?_pragma=journal_mode(WAL)&_pragma=busy_timeout(5000)")
	if err != nil {
		return err
	}
	schema := `
	CREATE TABLE IF NOT EXISTS conversations (
		id TEXT PRIMARY KEY,
		title TEXT NOT NULL DEFAULT '',
		subtitle TEXT NOT NULL DEFAULT '',
		last_message TEXT NOT NULL DEFAULT '',
		avatar_url TEXT NOT NULL DEFAULT '',
		last_ts INTEGER NOT NULL DEFAULT 0,
		unread_count INTEGER NOT NULL DEFAULT 0,
		is_group INTEGER NOT NULL DEFAULT 0,
		is_pinned INTEGER NOT NULL DEFAULT 0,
		is_muted INTEGER NOT NULL DEFAULT 0
	);
	CREATE TABLE IF NOT EXISTS messages (
		id TEXT NOT NULL,
		conversation_id TEXT NOT NULL,
		sender_id TEXT NOT NULL DEFAULT '',
		sender_name TEXT NOT NULL DEFAULT '',
		text TEXT NOT NULL DEFAULT '',
		media_url TEXT NOT NULL DEFAULT '',
		file_name TEXT NOT NULL DEFAULT '',
		reply_to_id TEXT NOT NULL DEFAULT '',
		reply_to_sender TEXT NOT NULL DEFAULT '',
		reply_to_text TEXT NOT NULL DEFAULT '',
		message_type TEXT NOT NULL DEFAULT 'text',
		status TEXT NOT NULL DEFAULT 'sent',
		ts INTEGER NOT NULL DEFAULT 0,
		is_mine INTEGER NOT NULL DEFAULT 0,
		PRIMARY KEY (conversation_id, id)
	);
	CREATE INDEX IF NOT EXISTS idx_messages_conv_ts ON messages(conversation_id, ts);
	`
	if _, err := db.Exec(schema); err != nil {
		_ = db.Close()
		return err
	}
	b.cacheDB = db
	return nil
}

func (b *bridgeServer) upsertConversationDB(c convRecord) {
	if b.cacheDB == nil || c.ID == "" {
		return
	}
	if _, err := b.cacheDB.Exec(`
		INSERT INTO conversations (id, title, subtitle, last_message, avatar_url, last_ts, unread_count, is_group, is_pinned, is_muted)
		VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
		ON CONFLICT(id) DO UPDATE SET
			title = CASE WHEN excluded.title != '' THEN excluded.title ELSE conversations.title END,
			subtitle = CASE WHEN excluded.subtitle != '' THEN excluded.subtitle ELSE conversations.subtitle END,
			last_message = CASE WHEN excluded.last_ts >= conversations.last_ts AND excluded.last_message != '' THEN excluded.last_message ELSE conversations.last_message END,
			avatar_url = CASE WHEN excluded.avatar_url != '' THEN excluded.avatar_url ELSE conversations.avatar_url END,
			last_ts = MAX(conversations.last_ts, excluded.last_ts),
			unread_count = CASE WHEN excluded.unread_count >= 0 THEN excluded.unread_count ELSE conversations.unread_count END,
			is_group = MAX(conversations.is_group, excluded.is_group)
	`, c.ID, c.Title, c.Subtitle, c.LastMessage, c.AvatarURL, c.LastTs, c.UnreadCount, boolToInt(c.IsGroup), boolToInt(c.IsPinned), boolToInt(c.IsMuted)); err != nil {
		fmt.Fprintf(os.Stderr, "[wa-bridge] upsert conversation error: %v\n", err)
	}
}

func (b *bridgeServer) saveMessageDB(m msgRecord) {
	if b.cacheDB == nil || m.ConversationID == "" || m.ID == "" {
		return
	}
	if _, err := b.cacheDB.Exec(`
		INSERT INTO messages (id, conversation_id, sender_id, sender_name, text, media_url, file_name, reply_to_id, reply_to_sender, reply_to_text, message_type, status, ts, is_mine)
		VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
		ON CONFLICT(conversation_id, id) DO UPDATE SET
			sender_name = CASE
				WHEN excluded.sender_name != '' AND excluded.sender_name != excluded.sender_id AND substr(excluded.sender_name, 1, 1) != '+'
					THEN excluded.sender_name
				WHEN messages.sender_name = '' OR messages.sender_name = messages.sender_id
					THEN excluded.sender_name
				ELSE messages.sender_name
			END,
			text = CASE WHEN excluded.text != '' THEN excluded.text ELSE messages.text END,
			media_url = CASE WHEN excluded.media_url != '' THEN excluded.media_url ELSE messages.media_url END,
			status = excluded.status
	`, m.ID, m.ConversationID, m.SenderID, m.SenderName, m.Text, m.MediaURL, m.FileName,
		m.ReplyToID, m.ReplyToSender, m.ReplyToText, m.MessageType, m.Status, m.Ts, boolToInt(m.IsMine)); err != nil {
		fmt.Fprintf(os.Stderr, "[wa-bridge] save message error: %v\n", err)
	}
}

func (b *bridgeServer) listConversationsDB(limit int) []convRecord {
	if b.cacheDB == nil {
		return []convRecord{}
	}
	if limit <= 0 {
		limit = 80
	}
	rows, err := b.cacheDB.Query(`
		SELECT id, title, subtitle, last_message, avatar_url, last_ts, unread_count, is_group, is_pinned, is_muted
		FROM conversations
		ORDER BY is_pinned DESC, last_ts DESC, title ASC
		LIMIT ?
	`, limit)
	if err != nil {
		return []convRecord{}
	}
	defer rows.Close()
	out := make([]convRecord, 0, limit)
	for rows.Next() {
		var c convRecord
		var isGroup, isPinned, isMuted int
		if err := rows.Scan(&c.ID, &c.Title, &c.Subtitle, &c.LastMessage, &c.AvatarURL,
			&c.LastTs, &c.UnreadCount, &isGroup, &isPinned, &isMuted); err != nil {
			fmt.Fprintf(os.Stderr, "[wa-bridge] scan conversation error: %v\n", err)
			continue
		}
		c.IsGroup = isGroup != 0
		c.IsPinned = isPinned != 0
		c.IsMuted = isMuted != 0
		if c.Title == "" {
			c.Title = c.ID
		}
		out = append(out, c)
	}
	if err := rows.Err(); err != nil {
		fmt.Fprintf(os.Stderr, "[wa-bridge] list conversations rows error: %v\n", err)
	}
	return out
}

func (b *bridgeServer) getMessagesDB(convID, beforeID string, limit int) []msgRecord {
	if b.cacheDB == nil || convID == "" {
		return []msgRecord{}
	}
	if limit <= 0 {
		limit = 60
	}

	var rows *sql.Rows
	var err error
	if beforeID != "" {
		var beforeTs int64
		if scanErr := b.cacheDB.QueryRow(`SELECT ts FROM messages WHERE conversation_id = ? AND id = ?`, convID, beforeID).Scan(&beforeTs); scanErr != nil || beforeTs <= 0 {
			return []msgRecord{}
		}
		rows, err = b.cacheDB.Query(`
			SELECT id, conversation_id, sender_id, sender_name, text, media_url, file_name,
			       reply_to_id, reply_to_sender, reply_to_text, message_type, status, ts, is_mine
			FROM messages
			WHERE conversation_id = ? AND (ts < ? OR (ts = ? AND id < ?))
			ORDER BY ts DESC, id DESC
			LIMIT ?
		`, convID, beforeTs, beforeTs, beforeID, limit)
	} else {
		rows, err = b.cacheDB.Query(`
			SELECT id, conversation_id, sender_id, sender_name, text, media_url, file_name,
			       reply_to_id, reply_to_sender, reply_to_text, message_type, status, ts, is_mine
			FROM messages
			WHERE conversation_id = ?
			ORDER BY ts DESC, id DESC
			LIMIT ?
		`, convID, limit)
	}
	if err != nil {
		fmt.Fprintf(os.Stderr, "[wa-bridge] query messages error: %v\n", err)
		return []msgRecord{}
	}
	defer rows.Close()

	out := make([]msgRecord, 0, limit)
	for rows.Next() {
		var m msgRecord
		var isMine int
		if err := rows.Scan(&m.ID, &m.ConversationID, &m.SenderID, &m.SenderName, &m.Text,
			&m.MediaURL, &m.FileName, &m.ReplyToID, &m.ReplyToSender, &m.ReplyToText,
			&m.MessageType, &m.Status, &m.Ts, &isMine); err != nil {
			fmt.Fprintf(os.Stderr, "[wa-bridge] scan message error: %v\n", err)
			continue
		}
		m.IsMine = isMine != 0
		out = append(out, m)
	}
	if err := rows.Err(); err != nil {
		fmt.Fprintf(os.Stderr, "[wa-bridge] messages rows error: %v\n", err)
	}
	sort.SliceStable(out, func(i, j int) bool {
		if out[i].Ts != out[j].Ts {
			return out[i].Ts < out[j].Ts
		}
		return out[i].ID < out[j].ID
	})
	return out
}

func (b *bridgeServer) resolveName(jid types.JID, pushName string) string {
	key := jid.ToNonAD().String()
	if pushName != "" {
		b.mu.Lock()
		if b.names[key] == "" {
			b.names[key] = pushName
		}
		b.mu.Unlock()
	}
	b.mu.Lock()
	name := b.names[key]
	cli := b.client
	b.mu.Unlock()
	if name != "" {
		return name
	}
	if cli != nil && cli.Store != nil && cli.Store.Contacts != nil && !jid.IsEmpty() {
		if info, err := cli.Store.Contacts.GetContact(b.ctx, jid.ToNonAD()); err == nil && info.Found {
			resolved := info.FullName
			if resolved == "" {
				resolved = info.FirstName
			}
			if resolved == "" {
				resolved = info.PushName
			}
			if resolved == "" {
				resolved = info.BusinessName
			}
			if resolved != "" {
				b.mu.Lock()
				b.names[key] = resolved
				b.mu.Unlock()
				return resolved
			}
		}
	}
	if pushName != "" {
		return pushName
	}
	if jid.Server == types.HiddenUserServer {
		return "Thành viên WhatsApp"
	}
	if jid.User != "" {
		return "+" + jid.User
	}
	return "WhatsApp"
}

func extractWhatsAppContent(msg *waE2E.Message) (text, msgType, fileName, replyID, replyText string) {
	if msg == nil {
		return "", "text", "", "", ""
	}
	if conv := msg.GetConversation(); conv != "" {
		return conv, "text", "", "", ""
	}
	if ext := msg.GetExtendedTextMessage(); ext != nil {
		if ci := ext.GetContextInfo(); ci != nil {
			replyID = ci.GetStanzaID()
			if q := ci.GetQuotedMessage(); q != nil {
				replyText, _, _, _, _ = extractWhatsAppContent(q)
			}
		}
		return ext.GetText(), "text", "", replyID, replyText
	}
	if img := msg.GetImageMessage(); img != nil {
		capText := img.GetCaption()
		if capText == "" {
			capText = "[Hình ảnh]"
		}
		return capText, "image", "", "", ""
	}
	if vid := msg.GetVideoMessage(); vid != nil {
		capText := vid.GetCaption()
		if capText == "" {
			capText = "[Video]"
		}
		return capText, "video", "", "", ""
	}
	if doc := msg.GetDocumentMessage(); doc != nil {
		fn := doc.GetFileName()
		capText := doc.GetCaption()
		if capText == "" {
			if fn != "" {
				capText = "[Tệp] " + fn
			} else {
				capText = "[Tệp đính kèm]"
			}
		}
		return capText, "file", fn, "", ""
	}
	if msg.GetAudioMessage() != nil {
		return "[Tin nhắn thoại]", "audio", "", "", ""
	}
	if msg.GetStickerMessage() != nil {
		return "[Sticker]", "sticker", "", "", ""
	}
	if msg.GetLocationMessage() != nil {
		return "[Vị trí]", "location", "", "", ""
	}
	return "", "text", "", "", ""
}

func (b *bridgeServer) downloadIncomingImage(cli *whatsmeow.Client, msgID string, img *waE2E.ImageMessage) string {
	if cli == nil || img == nil {
		return ""
	}
	mediaDir := filepath.Join(b.dataDir, "media")
	_ = os.MkdirAll(mediaDir, 0o700)
	ext := ".jpg"
	if mt := img.GetMimetype(); strings.Contains(mt, "png") {
		ext = ".png"
	} else if strings.Contains(mt, "webp") {
		ext = ".webp"
	}
	safeID := strings.Map(func(r rune) rune {
		if (r >= 'a' && r <= 'z') || (r >= 'A' && r <= 'Z') || (r >= '0' && r <= '9') || r == '_' || r == '-' {
			return r
		}
		return '_'
	}, msgID)
	outPath := filepath.Join(mediaDir, safeID+ext)
	if _, err := os.Stat(outPath); err == nil {
		return outPath
	}
	data, err := cli.Download(b.ctx, img)
	if err != nil || len(data) == 0 {
		return ""
	}
	if err := os.WriteFile(outPath, data, 0o600); err != nil {
		return ""
	}
	return outPath
}

func (b *bridgeServer) syncMetadata(cli *whatsmeow.Client) {
	if cli == nil {
		return
	}
	if contacts, err := cli.Store.Contacts.GetAllContacts(b.ctx); err == nil {
		for jid, info := range contacts {
			name := info.FullName
			if name == "" {
				name = info.PushName
			}
			if name == "" {
				name = info.BusinessName
			}
			if name == "" {
				continue
			}
			key := jid.ToNonAD().String()
			b.mu.Lock()
			b.names[key] = name
			b.mu.Unlock()
			if b.cacheDB != nil {
				_, _ = b.cacheDB.Exec(`
					UPDATE messages SET sender_name = ?
					WHERE sender_id = ? AND is_mine = 0
					  AND (sender_name = '' OR sender_name = sender_id OR substr(sender_name, 1, 1) = '+' OR sender_name = 'Thành viên WhatsApp')
				`, name, key)
			}
			b.upsertConversationDB(convRecord{
				ID:          key,
				Title:       name,
				Subtitle:    "+" + jid.User,
				UnreadCount: -1,
				IsGroup:     false,
			})
		}
	}

	if groups, err := cli.GetJoinedGroups(b.ctx); err == nil {
		for _, g := range groups {
			key := g.JID.ToNonAD().String()
			b.mu.Lock()
			b.names[key] = g.Name
			b.mu.Unlock()
			b.upsertConversationDB(convRecord{
				ID:          key,
				Title:       g.Name,
				Subtitle:    fmt.Sprintf("Nhóm WhatsApp · %d thành viên", len(g.Participants)),
				UnreadCount: -1,
				IsGroup:     true,
			})
		}
	}

	b.emitEvent("conversations.sync", map[string]any{
		"conversations": b.listConversationsDB(100),
	})
}

func (b *bridgeServer) handleEvent(rawEvt any) {
	switch evt := rawEvt.(type) {
	case *events.Connected:
		b.mu.Lock()
		cli := b.client
		b.mu.Unlock()
		accName := "WhatsApp"
		accHandle := ""
		if cli != nil && cli.Store != nil {
			if cli.Store.PushName != "" {
				accName = cli.Store.PushName
			}
			if cli.Store.ID != nil {
				accHandle = "+" + cli.Store.ID.User
			}
		}
		b.emitEvent("state.changed", map[string]any{
			"state":          "connected",
			"account_name":   accName,
			"account_handle": accHandle,
			"message":        "Đã kết nối WhatsApp",
		})
		go b.syncMetadata(cli)

	case *events.LoggedOut:
		b.emitEvent("state.changed", map[string]any{
			"state":   "disconnected",
			"message": "Thiết bị WhatsApp đã bị đăng xuất khỏi điện thoại",
		})

	case *events.ChatPresence:
		isTyping := evt.State == types.ChatPresenceComposing
		convID := evt.Chat.ToNonAD().String()
		senderName := b.resolveName(evt.Sender, "")
		b.emitEvent("typing", map[string]any{
			"conversation_id": convID,
			"sender_name":     senderName,
			"typing":          isTyping,
		})

	case *events.HistorySync:
		if evt.Data == nil {
			return
		}
		for _, conv := range evt.Data.GetConversations() {
			jidStr := conv.GetID()
			if jidStr == "" || strings.HasSuffix(jidStr, "@broadcast") {
				continue
			}
			parsedJID, _ := types.ParseJID(jidStr)
			normID := jidStr
			if !parsedJID.IsEmpty() {
				normID = parsedJID.ToNonAD().String()
			}
			title := conv.GetName()
			if title == "" {
				title = b.resolveName(parsedJID, "")
			}
			isGroup := parsedJID.Server == types.GroupServer
			var latestTs int64
			var latestPreview string
			for _, hm := range conv.GetMessages() {
				wm := hm.GetMessage()
				if wm == nil || wm.GetKey() == nil {
					continue
				}
				text, mType, fName, rID, rText := extractWhatsAppContent(wm.GetMessage())
				if text == "" && fName == "" {
					continue
				}
				tsMs := int64(wm.GetMessageTimestamp()) * 1000
				if tsMs <= 0 {
					tsMs = time.Now().UnixMilli()
				}
				isMine := wm.GetKey().GetFromMe()
				senderStr := wm.GetParticipant()
				if senderStr == "" {
					senderStr = normID
				}
				senderJID, _ := types.ParseJID(senderStr)
				senderName := "Bạn"
				if !isMine {
					senderName = b.resolveName(senderJID, wm.GetPushName())
				}
				rec := msgRecord{
					ID:             wm.GetKey().GetID(),
					ConversationID: normID,
					SenderID:       senderStr,
					SenderName:     senderName,
					Text:           text,
					FileName:       fName,
					ReplyToID:      rID,
					ReplyToText:    rText,
					MessageType:    mType,
					Status:         "sent",
					Ts:             tsMs,
					IsMine:         isMine,
				}
				b.saveMessageDB(rec)
				if tsMs >= latestTs {
					latestTs = tsMs
					latestPreview = text
				}
			}
			if latestTs == 0 && conv.GetConversationTimestamp() > 0 {
				latestTs = int64(conv.GetConversationTimestamp()) * 1000
			}
			b.upsertConversationDB(convRecord{
				ID:          normID,
				Title:       title,
				Subtitle:    ternary(isGroup, "Nhóm WhatsApp", "WhatsApp"),
				LastMessage: latestPreview,
				LastTs:      latestTs,
				UnreadCount: int(conv.GetUnreadCount()),
				IsGroup:     isGroup,
			})
		}
		b.emitEvent("conversations.sync", map[string]any{
			"conversations": b.listConversationsDB(100),
		})

	case *events.Message:
		if evt.Info.Chat.Server == types.BroadcastServer {
			return
		}
		text, mType, fName, rID, rText := extractWhatsAppContent(evt.Message)
		if text == "" && fName == "" {
			return
		}
		convID := evt.Info.Chat.ToNonAD().String()
		senderID := evt.Info.Sender.ToNonAD().String()
		isMine := evt.Info.IsFromMe
		senderName := "Bạn"
		if !isMine {
			senderName = b.resolveName(evt.Info.Sender, evt.Info.PushName)
		}
		var mediaURL string
		if mType == "image" && evt.Message != nil && evt.Message.GetImageMessage() != nil {
			b.mu.Lock()
			cli := b.client
			b.mu.Unlock()
			mediaURL = b.downloadIncomingImage(cli, evt.Info.ID, evt.Message.GetImageMessage())
		}
		tsMs := evt.Info.Timestamp.UnixMilli()
		if tsMs <= 0 {
			tsMs = time.Now().UnixMilli()
		}
		rec := msgRecord{
			ID:             evt.Info.ID,
			ConversationID: convID,
			SenderID:       senderID,
			SenderName:     senderName,
			Text:           text,
			MediaURL:       mediaURL,
			FileName:       fName,
			ReplyToID:      rID,
			ReplyToText:    rText,
			MessageType:    mType,
			Status:         "sent",
			Ts:             tsMs,
			IsMine:         isMine,
		}
		b.saveMessageDB(rec)
		convTitle := b.resolveName(evt.Info.Chat, ternary(!evt.Info.IsGroup && !isMine, evt.Info.PushName, ""))
		b.upsertConversationDB(convRecord{
			ID:          convID,
			Title:       convTitle,
			Subtitle:    ternary(evt.Info.IsGroup, "Nhóm WhatsApp", "WhatsApp"),
			LastMessage: text,
			LastTs:      tsMs,
			UnreadCount: -1,
			IsGroup:     evt.Info.IsGroup,
		})
		payload := map[string]any{
			"id":                 rec.ID,
			"conversation_id":    rec.ConversationID,
			"conversation_title": convTitle,
			"sender_id":          rec.SenderID,
			"sender_name":        rec.SenderName,
			"text":               rec.Text,
			"media_url":          rec.MediaURL,
			"file_name":          rec.FileName,
			"reply_to_id":        rec.ReplyToID,
			"reply_to_sender":    rec.ReplyToSender,
			"reply_to_text":      rec.ReplyToText,
			"message_type":       rec.MessageType,
			"status":             rec.Status,
			"ts":                 rec.Ts,
			"is_mine":            rec.IsMine,
		}
		b.emitEvent("message.new", payload)
	}
}

func (b *bridgeServer) handleConnect(params map[string]any) error {
	if dd, ok := params["data_dir"].(string); ok && dd != "" {
		b.dataDir = dd
	}
	if err := b.ensureCacheDB(); err != nil {
		return fmt.Errorf("cache db error: %w", err)
	}

	b.mu.Lock()
	if b.client != nil && b.client.IsConnected() {
		b.mu.Unlock()
		return nil
	}
	if b.container == nil {
		dbPath := filepath.Join(b.dataDir, "whatsmeow.db")
		dsn := "file:" + dbPath + "?_pragma=foreign_keys(1)&_pragma=busy_timeout(5000)"
		cont, err := sqlstore.New(b.ctx, "sqlite", dsn, waLog.Noop)
		if err != nil {
			b.mu.Unlock()
			return fmt.Errorf("sqlstore init failed: %w", err)
		}
		b.container = cont
	}
	deviceStore, err := b.container.GetFirstDevice(b.ctx)
	if err != nil {
		b.mu.Unlock()
		return fmt.Errorf("device store error: %w", err)
	}
	cli := whatsmeow.NewClient(deviceStore, waLog.Noop)
	cli.AddEventHandler(b.handleEvent)
	b.client = cli
	b.mu.Unlock()

	if cli.Store.ID == nil {
		qrChan, err := cli.GetQRChannel(b.ctx)
		if err != nil {
			return fmt.Errorf("qr channel error: %w", err)
		}
		if err := cli.Connect(); err != nil {
			return fmt.Errorf("connect error: %w", err)
		}
		go func() {
			for item := range qrChan {
				switch item.Event {
				case "code":
					b.emitEvent("auth.qr", map[string]any{
						"code":   item.Code,
						"prompt": "Mở WhatsApp trên điện thoại → Thiết bị đã liên kết → Liên kết thiết bị và quét mã QR này.",
					})
				case "timeout":
					b.emitEvent("state.changed", map[string]any{
						"state":   "error",
						"message": "Mã QR WhatsApp đã hết hạn. Nhấn Kết nối ngay để tạo mã mới.",
					})
				case "error":
					b.emitEvent("state.changed", map[string]any{
						"state":   "error",
						"message": "Lỗi xác thực QR WhatsApp.",
					})
				}
			}
		}()
	} else {
		if err := cli.Connect(); err != nil {
			return fmt.Errorf("reconnect error: %w", err)
		}
	}
	return nil
}

func (b *bridgeServer) handleDisconnect() {
	b.mu.Lock()
	cli := b.client
	b.client = nil
	b.mu.Unlock()
	if cli != nil {
		cli.Disconnect()
	}
	b.emitEvent("state.changed", map[string]any{
		"state":   "disconnected",
		"message": "Đã ngắt kết nối WhatsApp",
	})
}

func (b *bridgeServer) handleLogout() {
	b.mu.Lock()
	cli := b.client
	b.client = nil
	b.mu.Unlock()
	if cli != nil {
		_ = cli.Logout(b.ctx)
		cli.Disconnect()
	}
	if b.cacheDB != nil {
		_, _ = b.cacheDB.Exec(`DELETE FROM messages; DELETE FROM conversations;`)
	}
	b.emitEvent("state.changed", map[string]any{
		"state":   "disconnected",
		"message": "Đã đăng xuất WhatsApp",
	})
}

func (b *bridgeServer) handleSendMessage(params map[string]any) (any, error) {
	b.mu.Lock()
	cli := b.client
	b.mu.Unlock()
	if cli == nil || !cli.IsConnected() {
		return nil, fmt.Errorf("WhatsApp chưa kết nối")
	}
	convID, _ := params["conversation_id"].(string)
	text, _ := params["text"].(string)
	replyToID, _ := params["reply_to_id"].(string)
	text = strings.TrimSpace(text)
	if convID == "" || text == "" {
		return nil, fmt.Errorf("thiếu conversation_id hoặc nội dung")
	}
	targetJID, err := types.ParseJID(convID)
	if err != nil {
		return nil, fmt.Errorf("JID không hợp lệ: %w", err)
	}

	var waMsg *waE2E.Message
	if replyToID != "" {
		waMsg = &waE2E.Message{
			ExtendedTextMessage: &waE2E.ExtendedTextMessage{
				Text: proto.String(text),
				ContextInfo: &waE2E.ContextInfo{
					StanzaID: proto.String(replyToID),
				},
			},
		}
	} else {
		waMsg = &waE2E.Message{
			Conversation: proto.String(text),
		}
	}

	resp, err := cli.SendMessage(b.ctx, targetJID, waMsg)
	if err != nil {
		return nil, err
	}
	tsMs := resp.Timestamp.UnixMilli()
	if tsMs <= 0 {
		tsMs = time.Now().UnixMilli()
	}
	rec := msgRecord{
		ID:             resp.ID,
		ConversationID: targetJID.ToNonAD().String(),
		SenderID:       cli.Store.ID.ToNonAD().String(),
		SenderName:     "Bạn",
		Text:           text,
		ReplyToID:      replyToID,
		MessageType:    "text",
		Status:         "sent",
		Ts:             tsMs,
		IsMine:         true,
	}
	b.saveMessageDB(rec)
	b.upsertConversationDB(convRecord{
		ID:          rec.ConversationID,
		LastMessage: text,
		LastTs:      tsMs,
		UnreadCount: -1,
		IsGroup:     targetJID.Server == types.GroupServer,
	})
	return map[string]any{"message": rec}, nil
}

func (b *bridgeServer) handleSendAttachment(params map[string]any) (any, error) {
	b.mu.Lock()
	cli := b.client
	b.mu.Unlock()
	if cli == nil || !cli.IsConnected() {
		return nil, fmt.Errorf("WhatsApp chưa kết nối")
	}
	convID, _ := params["conversation_id"].(string)
	filePath, _ := params["file_path"].(string)
	caption, _ := params["caption"].(string)
	targetJID, err := types.ParseJID(convID)
	if err != nil {
		return nil, fmt.Errorf("JID không hợp lệ: %w", err)
	}
	const maxAttachmentBytes = 50 * 1024 * 1024
	fi, err := os.Stat(filePath)
	if err != nil || !fi.Mode().IsRegular() {
		return nil, fmt.Errorf("tệp đính kèm không hợp lệ")
	}
	if fi.Size() > maxAttachmentBytes {
		return nil, fmt.Errorf("tệp đính kèm vượt quá giới hạn 50 MB")
	}
	data, err := os.ReadFile(filePath)
	if err != nil {
		return nil, fmt.Errorf("không đọc được tệp: %w", err)
	}
	fileName := filepath.Base(filePath)
	ext := strings.ToLower(filepath.Ext(fileName))
	mimeType := mime.TypeByExtension(ext)
	if mimeType == "" {
		mimeType = http.DetectContentType(data)
	}

	var waMsg *waE2E.Message
	msgType := "file"
	preview := caption

	switch ext {
	case ".jpg", ".jpeg", ".png", ".webp":
		msgType = "image"
		up, err := cli.Upload(b.ctx, data, whatsmeow.MediaImage)
		if err != nil {
			return nil, err
		}
		waMsg = &waE2E.Message{
			ImageMessage: &waE2E.ImageMessage{
				Caption:       proto.String(caption),
				Mimetype:      proto.String(mimeType),
				URL:           &up.URL,
				DirectPath:    &up.DirectPath,
				MediaKey:      up.MediaKey,
				FileEncSHA256: up.FileEncSHA256,
				FileSHA256:    up.FileSHA256,
				FileLength:    &up.FileLength,
			},
		}
		if preview == "" {
			preview = "[Hình ảnh]"
		}
	case ".mp4", ".mov", ".mkv", ".webm":
		msgType = "video"
		up, err := cli.Upload(b.ctx, data, whatsmeow.MediaVideo)
		if err != nil {
			return nil, err
		}
		waMsg = &waE2E.Message{
			VideoMessage: &waE2E.VideoMessage{
				Caption:       proto.String(caption),
				Mimetype:      proto.String(mimeType),
				URL:           &up.URL,
				DirectPath:    &up.DirectPath,
				MediaKey:      up.MediaKey,
				FileEncSHA256: up.FileEncSHA256,
				FileSHA256:    up.FileSHA256,
				FileLength:    &up.FileLength,
			},
		}
		if preview == "" {
			preview = "[Video]"
		}
	default:
		up, err := cli.Upload(b.ctx, data, whatsmeow.MediaDocument)
		if err != nil {
			return nil, err
		}
		waMsg = &waE2E.Message{
			DocumentMessage: &waE2E.DocumentMessage{
				Title:         proto.String(fileName),
				FileName:      proto.String(fileName),
				Caption:       proto.String(caption),
				Mimetype:      proto.String(mimeType),
				URL:           &up.URL,
				DirectPath:    &up.DirectPath,
				MediaKey:      up.MediaKey,
				FileEncSHA256: up.FileEncSHA256,
				FileSHA256:    up.FileSHA256,
				FileLength:    &up.FileLength,
			},
		}
		if preview == "" {
			preview = "[Tệp] " + fileName
		}
	}

	resp, err := cli.SendMessage(b.ctx, targetJID, waMsg)
	if err != nil {
		return nil, err
	}
	tsMs := resp.Timestamp.UnixMilli()
	if tsMs <= 0 {
		tsMs = time.Now().UnixMilli()
	}
	rec := msgRecord{
		ID:             resp.ID,
		ConversationID: targetJID.ToNonAD().String(),
		SenderID:       cli.Store.ID.ToNonAD().String(),
		SenderName:     "Bạn",
		Text:           preview,
		MediaURL:       ternary(msgType == "image", filePath, ""),
		FileName:       fileName,
		MessageType:    msgType,
		Status:         "sent",
		Ts:             tsMs,
		IsMine:         true,
	}
	b.saveMessageDB(rec)
	b.upsertConversationDB(convRecord{
		ID:          rec.ConversationID,
		LastMessage: preview,
		LastTs:      tsMs,
		UnreadCount: -1,
		IsGroup:     targetJID.Server == types.GroupServer,
	})
	return map[string]any{"message": rec}, nil
}

func (b *bridgeServer) handleMarkRead(params map[string]any) {
	b.mu.Lock()
	cli := b.client
	b.mu.Unlock()
	if cli == nil || !cli.IsConnected() {
		return
	}
	convID, _ := params["conversation_id"].(string)
	msgID, _ := params["message_id"].(string)
	if convID == "" || msgID == "" {
		return
	}
	chatJID, err := types.ParseJID(convID)
	if err != nil {
		return
	}
	_ = cli.MarkRead(b.ctx, []types.MessageID{msgID}, time.Now(), chatJID, types.EmptyJID)
	if b.cacheDB != nil {
		_, _ = b.cacheDB.Exec(`UPDATE conversations SET unread_count = 0 WHERE id = ?`, convID)
	}
}

func (b *bridgeServer) dispatch(req rpcRequest) {
	params := map[string]any{}
	if len(req.Params) > 0 {
		_ = json.Unmarshal(req.Params, &params)
	}

	switch req.Method {
	case "ping":
		b.replyOK(req.ID, map[string]any{"pong": true, "engine": "whatsmeow"})
	case "connect", "request_qr":
		if err := b.handleConnect(params); err != nil {
			b.emitEvent("state.changed", map[string]any{"state": "error", "message": err.Error()})
			b.replyErr(req.ID, -32000, err.Error())
			return
		}
		b.replyOK(req.ID, map[string]any{"started": true})
	case "disconnect":
		b.handleDisconnect()
		b.replyOK(req.ID, map[string]any{"ok": true})
	case "logout":
		b.handleLogout()
		b.replyOK(req.ID, map[string]any{"ok": true})
	case "list_conversations":
		limit := 80
		if v, ok := params["limit"].(float64); ok && v > 0 {
			limit = int(v)
		}
		b.replyOK(req.ID, map[string]any{"conversations": b.listConversationsDB(limit)})
	case "get_messages":
		convID, _ := params["conversation_id"].(string)
		beforeID, _ := params["before_id"].(string)
		limit := 60
		if v, ok := params["limit"].(float64); ok && v > 0 {
			limit = int(v)
		}
		b.replyOK(req.ID, map[string]any{"messages": b.getMessagesDB(convID, beforeID, limit)})
	case "send_message":
		res, err := b.handleSendMessage(params)
		if err != nil {
			b.replyErr(req.ID, -32000, err.Error())
			return
		}
		b.replyOK(req.ID, res)
	case "send_attachment":
		res, err := b.handleSendAttachment(params)
		if err != nil {
			b.replyErr(req.ID, -32000, err.Error())
			return
		}
		b.replyOK(req.ID, res)
	case "mark_read":
		b.handleMarkRead(params)
		b.replyOK(req.ID, map[string]any{"ok": true})
	default:
		b.replyErr(req.ID, -32601, "Unknown method: "+req.Method)
	}
}

func boolToInt(v bool) int {
	if v {
		return 1
	}
	return 0
}

func ternary[T any](cond bool, a, b T) T {
	if cond {
		return a
	}
	return b
}

func main() {
	dataDir := flag.String("data-dir", ".noza-wa-data", "Directory for WhatsApp session and cache databases")
	flag.Parse()

	srv := newBridgeServer(*dataDir)
	defer func() {
		srv.handleDisconnect()
		if srv.cacheDB != nil {
			_ = srv.cacheDB.Close()
		}
		srv.cancel()
	}()

	scanner := bufio.NewScanner(os.Stdin)
	scanner.Buffer(make([]byte, 0, 64*1024), 8*1024*1024)
	for scanner.Scan() {
		line := strings.TrimSpace(scanner.Text())
		if line == "" {
			continue
		}
		var req rpcRequest
		if err := json.Unmarshal([]byte(line), &req); err != nil {
			continue
		}
		srv.dispatch(req)
	}
}
