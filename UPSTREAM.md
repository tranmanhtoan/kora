# Upstream

This is a hardfork of [Zalos](https://github.com/cpfriend1721994/zalos). No changes are sent back.

| | |
| --- | --- |
| Base tag | `v1.7.1` |
| Base commit | `0e990006` |
| Last reviewed | `5a85c8c6` (2026-12-26) |

## Weekly review

Set aside one fixed session a week. Skipping a few weeks can leave the app unable to sign in.

1. Read the new Zalos commits in the protocol core:

   ```bash
   git fetch upstream
   git log --oneline <last-reviewed>..upstream/main -- \
     'src/core/network/zalo_session*' 'src/core/network/zalo_api_client*' \
     'src/core/network/zalo_crypto*' 'src/core/network/realtime_socket*' \
     'src/core/network/ws_*' src/core/crypto src/core/sync
   ```

2. Read the new commits of [zca-js](https://github.com/RFS-ADRENO/zca-js), above all sign-in and the listener.
3. A fix that only touches the core: `git cherry-pick -x`. A fix mixed with `ZaloClient` or QML: read it, write it
   again, and put the original commit hash in the commit message.
4. Run the tests, try it on a secondary account, then update "Last reviewed" above.

New Zalos features are not taken by default. Open an issue for each one that is wanted.

## Review log

### 2026-12-26, up to `5a85c8c6` (1.7.4)

Taken, written again in our structure: the black window (`f006bace`), the window that shrank after a notification and
pictures that stayed missing on a weak network (both inside `760353a7`), message order with a wrong clock (`82476073`),
a waiting recall or deletion at quit (`ba5583a5`, `4ef274e1`), another person's picture as your avatar (`e2cd42ba`),
theme previews (`3a87dfcc`), constant redraw and two binding loops (`39e6372c`, `043c4383`), @ tags in captions, drafts,
edits, scheduled messages and replies (`d2ddf2f4`, `c97af752`), drafts and unsent files (`079f64d6`), the QR code after
signing out (`f99348e6`), the original picture in the conversation info (`60f78da1`), closing during store upkeep
(`c9c12f9f`) and joined emoji (`6138c1b2`, its join table put into our copy of the font).

Left out of those: the link colour on tags, swapping the picture in an open viewer once the original arrives, loading
pictures again the moment the connection returns, the account menu changes and the memory trimming.

Protocol core: `c97af752` is the only fix (the tag type in quoted replies). `ff2f60fb`, `559aa0a2`, `745c6c24`,
`6db6ddae`, `153e1401` and `a5ed54f0` only move or remove code. No security fix is named in the range.

Not taken:

| Commits | Why |
| --- | --- |
| `1806288f` | Not a fault here: the notification list listens to the client's reminder signal itself. |
| `5d13b0e2` | Already in our test support. |
| `3e23fdef` `23c75bec` `0c4e34c5` `cbed7152` | AppImage, musl, 32-bit and allocator updates. |
| `d11d1112` `541e08eb` `71c35249` `dd2de25b` `001f17fa` `93b266a1` `af91b482` `e6176437` `af6e5235` `dc326cf7` `343d195e` `59e77271` `b7ae1598` `79204ea8` `ab4fefa4` `5a695072` `f4177efd` `875bd47a` `55d95e7d` `a4438d0d` `cfd7cf29` `c389d7a0` `1a0da488` `170ea391` `357b66e1` | Code moved around. |
| `0614fcdf` `a6c13301` `e96203a1` `0c947e5e` `fcb7c884` `8e460ce6` `50051a34` `cdd70a19` `499fa679` `5be670c1` `6369855d` `2ae99e51` | Speed and memory work. We changed message rows, scrolling and photo loading ourselves. |
| `0b920ae2` `24614ea2` `310e2538` `e57ff100` `38c89fb6` `1d83f80a` `ac25919e` `8f8ec3fa` `4af8355d` `62892684` `67276376` `ddc19f9f` `01cb733e` | New features. |

### 2026-12-25, up to `060aa347` (1.7.2)

Taken: every fix listed for 1.7.2, translating captions and link messages (`d4c6e929`, the next change builds on it) and
building only the visible parts of a message row (`7ba62086`).

Not taken:

| Commits | Why |
| --- | --- |
| `22bcd662` `74ac9e6d` `5560a012` `2116ed4e` `1a276cf6` `b458a3c4` `44280bd2` `0a9cb9c0` `b159b948` `104e1f3d` | Code moved around. The signal split in `74ac9e6d` that stops the chat list from jumping was written again here. |
| `a7c02e8f` | Backup and restore off the window thread. Useful, but it rewrites the offline store; worth its own session. |
| `052f22d1` | Phone backups read page by page. The decrypted messages stay on disk until the import ends. |
| `78e11847` `89fa8ca7` | Only for video calls without graphics acceleration, and for screen sharing on Linux. |
| `d9e4caf5` | Faster search in the forward window, small gain. |
| `e14661a6` `48f7c0f7` | New features: noise suppression, icons in the label badge setting. |

The next cherry-picks will conflict more often, because Zalos has split `ZaloClient` and `CallBridge` into smaller files.
