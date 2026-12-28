# Cloud backup

The app can keep an encrypted copy of messages and saved media in a place the user owns: Google Drive, OneDrive, a
folder, or S3-compatible storage. The code is in `src/core/backup/`; the pages are
`src/qml/settings/SettingsCloudBackup*.qml`.

## Places

`<account>` is a hash of the account ID. Everything stored is encrypted before it leaves the computer, whatever the
place.

| Kind (`state.json`) | Where the objects are | Kept in the system keyring |
| --- | --- | --- |
| `s3` (also when missing) | `<prefix>/<account>/` in the bucket | Secret access key |
| `folder` | `<folder>/<account>/`, with real sub-folders | Nothing |
| `drive` | `Nola backup/<account>/` in My Drive, object names used whole, slashes included | Google refresh token |
| `onedrive` | `Apps/<registered app name>/<account>/`, with `/` in names written as `~` | Microsoft refresh token |

A policy can restrict the kinds (`BackupEngine::setAllowedKinds`). A backup in a place that is no longer allowed stops;
it can still be restored from and moved elsewhere.

## What is stored

Below the place:

| Object | Content |
| --- | --- |
| `key` | The master key, wrapped once with the passphrase and once with the recovery key |
| `d/<machine>/manifest` | The objects this computer relies on. Written last in every run |
| `d/<machine>/<random name>` | One month of messages, shared tables, or the list of media this computer relies on |
| `b/<2 hex>/<64 hex>` | One media file, shared by all computers of the account |

Each computer writes only to its own directory, plus `b/`. A restore merges the backups of all computers and never
replaces messages that are already there.

Hidden chats are not uploaded, and hiding a chat later removes it from the backup. Self-destructing messages are
uploaded without their media and leave the backup once their time is up.

## Encryption

Files are compressed with zstd and sealed with libsodium's `crypto_secretstream_xchacha20poly1305`. The object's name
and format version are authenticated, so a file that was changed, cut short or renamed is refused. The passphrase goes
through Argon2id (256 MiB, 3 passes). The provider still sees the number, size and time of the objects.

The master key is kept in the system keyring. Without a keyring the app asks for the secret key, or for a new sign-in,
and then the passphrase at each start, and writes none of them to disk.

Losing both the passphrase and the recovery key means losing the backup. Changing the passphrase does not shut out
someone who kept an old copy of `key` and knows the old passphrase.

## When it runs

A run starts 5 minutes after the last change and at most 30 minutes after the first one. A recall or a deletion starts
one after about a minute. Messages go first; media follows, about one minute per run.

A run that would replace a month with less than half of its messages stops and asks, unless recalls and deletions
explain the difference.

## Folders

The folder way needs no registration: point it at the folder that the OneDrive or Google Drive desktop program keeps in
step, at a USB drive or at a network share. The app proposes `<sync folder>/Nola backup` for the sync folders it finds
(the `OneDrive*` environment variables, a volume labelled "Google Drive", a mirrored `My Drive` in the home folder).

- The chosen folder is created once, during setup. If it later disappears (drive unplugged, folder renamed) the run
  fails and says so; it is never recreated somewhere else.
- Files are written under a temporary name and renamed. Full disk, missing folder and read-only folder have their own
  messages.
- Files that OneDrive keeps online only are downloaded when read. The app never pins or unpins them.
- Two computers may use one folder. Each writes to its own `d/<machine>/`, so delayed synchronisation cannot mix their
  manifests. Copies made by the sync program (`name (1)`, `name-PCNAME`) are not part of the backup and are ignored.
- Because another computer's manifest may arrive late, shared media in `b/` is not deleted from a folder once it holds
  the backup of more than one computer.
- Before setting up a second computer, wait until the folder has finished synchronising, so it finds `key`.

## Signing in to Google Drive or OneDrive

The system browser opens the provider's sign-in page: authorization code with PKCE (S256) and `state`, answered on
`http://127.0.0.1:<random port>`, abandoned after five minutes or on cancel. The app never sees the password. Tokens go
to the system keyring only, never to `state.json`, a URL of a page, or a log.

| Provider | Scopes | Turning backup off | Deleting data |
| --- | --- | --- | --- |
| Google | `drive.file` (only files the app itself made) | Sign-in forgotten on this computer; full removal at myaccount.google.com/connections | Permanent |
| Microsoft, work or school | `Files.ReadWrite.AppFolder offline_access openid profile` | Sign-in forgotten on this computer; full removal at myapps.microsoft.com | Permanent, or the recycle bin if refused |
| Microsoft, personal | same | Sign-in forgotten on this computer; full removal at account.live.com/consent/Manage | Recycle bin, and the app says so |

Nola never revokes the access itself: that would stop the backups of every other computer that uses the same account.
`openid profile` is only used to
show which account is connected. Requests that are throttled wait for as long as `Retry-After` asks, up to ten minutes.

## Moving to another place

"Chuyển sang nơi khác" copies every object of the account to the new place and then switches to it. The old place is not
touched; the user deletes it when it is no longer needed. A new place that already holds a backup made with another key
is refused. If the move fails or is cancelled, the old place stays in use and the new one may hold a partial copy.

## What removes data from the storage

| Event | Messages | Media |
| --- | --- | --- |
| Recall, delete for me, self-destruct time reached | Removed in the next run | Removed when no other message and no other computer needs the file |
| Chat deleted | The app asks first | Follows the answer |
| Sign out, change account, clear the cache or saved media | Kept | Kept |

Media is deleted only after the lists of all other computers were read. If one cannot be read, nothing is deleted.

## Saved media that gets smaller

Saved photos are rewritten without losing a pixel, equal files share their space on disk, and saved videos can be
re-encoded to H.265 (off by default). None of this changes what is already in the storage: a file is known by the hash
of its link, so it is not uploaded again. While backup is on, a video is re-encoded only after its original was
uploaded, so the storage keeps the better copy. Photos and videos of any size can be restored over a smaller one.

## Known limits

- With bucket versioning on, the provider keeps old copies, including recalled messages. The app warns about it.
- OneDrive, Google Drive's desktop program and many network drives keep their own old versions or a recycle bin for
  files in a synced folder. The app cannot see or empty those.
- Drive allows two files with one name. The app treats the oldest as the object and removes its own copy when it loses
  that race.
- A computer that is no longer used keeps its directory. Messages recalled later stay in it, and so does the media it
  lists. The user has to delete that directory in the storage console.
- "Delete data in storage" removes only what this computer uploaded, not `key` or other computers' data.
- A recall that was sent but not confirmed by the server before signing out can stay in the backup.
- Files over 1 GiB are skipped and counted in Settings.
- Uploading needs libcurl 7.87 or newer.
- Turning backup on for 500,000 messages blocks the window once for about a quarter of a second (debug build).

## Registering the app ids

The ids are build options, empty by default. With an empty id the tile explains that this build cannot sign in and
offers the folder way. Set them when configuring, or through environment variables of the same names on the first
configure:

```
-DZALOS_GOOGLE_CLIENT_ID=...  -DZALOS_GOOGLE_CLIENT_SECRET=...  -DZALOS_MICROSOFT_CLIENT_ID=...
```

Google (console.cloud.google.com):

1. Create a project and enable the Google Drive API.
2. In Google Auth Platform fill in Branding, choose the External audience and add the scope
   `https://www.googleapis.com/auth/drive.file`. It is a non-sensitive scope.
3. Publish the app ("In production"). While it is "Testing", only listed test users can sign in and refresh tokens
   expire after seven days.
4. Clients, Create client, application type "Desktop app". No redirect URI is entered: loopback addresses are allowed
   for this type. Copy the client id and the secret (shown when it is created). Google does not treat the secret of a
   desktop client as confidential.

Showing a name and logo on the consent screen needs Google's brand verification. A refresh token also stops working
after six months without use, and Google keeps at most 100 live ones per account and client.

Microsoft (entra.microsoft.com, App registrations):

1. New registration. The name is what users see and what the folder under `Apps` is called. Supported account types:
   "Accounts in any organizational directory and personal Microsoft accounts". Changing the name later does not move
   existing backups.
2. Authentication: add the platform "Mobile and desktop applications". The redirect URI box does not accept
   `http://127.0.0.1`, so add it in the Manifest: `publicClient.redirectUris` (or, in the older manifest format,
   `replyUrlsWithType` with type `InstalledClient`). The port is not compared.
3. API permissions, Microsoft Graph, delegated: `Files.ReadWrite.AppFolder`, `offline_access`, `openid`, `profile`.
4. Copy the Application (client) ID. Do not create a client secret: a desktop app sends none.

Without publisher verification the consent page says the publisher is unverified, and many organisations block such apps
until an administrator approves them.

## Tests

`test_seal`, `test_backup_*`, `test_s3_*`, `test_cloud_store` and `test_system_cloud_backup` use synthetic data and
loopback servers; Google and Microsoft are never contacted. The cases against MinIO are skipped until `scripts/ci/fetch-minio.sh` has fetched the server or `ZALOS_MINIO` points to it.

`ZALOS_BACKUP_MEASURE=500000 ./test_backup_engine longestMainThreadStall` prints the longest time the window was blocked.
