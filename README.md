# sailfish-account-immich

[Immich](https://immich.app) account integration for Sailfish OS. You add your
Immich server in **Settings › Accounts** and can then:

- browse your Immich library and albums in the **Gallery** app
- back up photos and videos from chosen folders on the phone automatically
- upload single photos and videos through the **Share** menu

It was inspired by Jolla's official
[sailfish-account-nextcloud](https://github.com/sailfishos/sailfish-account-nextcloud)
plugin and follows the same structure: an account provider with services,
Buteo sync plugins, a Gallery extension and Transfer Engine plugins.

Immich v2.x or newer is required.

## How it works

### Signing in

The account wizard asks for the server address, checks that an Immich server
answers there, and offers the login methods the server supports:

- **Email and password**
- **SSO (OAuth)**: the identity provider's login page opens in an embedded
  browser. The plugin uses PKCE and the web app's redirect URI,
  `<server>/auth/login`, which every working Immich OAuth setup already allows.
  When the provider redirects back there, the plugin takes the code and
  completes the login through the Immich API.
- **API key**

The session token (or API key) is stored by the system's signon service, like
the credentials of other Sailfish accounts.

### Custom headers

If a reverse proxy in front of the server needs its own credentials, for
example a Cloudflare Access service token (`CF-Access-Client-Id` and
`CF-Access-Client-Secret`), add them under **Custom headers**. You can do this
in the first step of the account wizard or later in the account settings. They
are sent with every request to the Immich server: sign-in, Gallery sync,
thumbnails, automatic upload and the Share menu.

- During sign-in, a redirect to another host is not followed, so the headers
  never leave the server.
- If the proxy itself uses `Authorization` (HTTP basic auth), the session token
  is sent as `x-immich-user-token` instead.
- Headers the app sets itself (`Host`, `Content-Type`, `x-api-key`, ...)
  cannot be overridden.
- The headers are stored in the account's settings, not in the signon secret
  store.
- They are **not** sent by the SSO login page or by video playback, which use
  the system browser engine and media player.

### Gallery

The `immich.Images` Buteo sync profile downloads the list of assets and albums,
including albums shared with you, into a local SQLite database. The Gallery
extension reads that database, so your library and albums are listed even
offline.

Photos are not copied to the phone. Thumbnails are fetched as they scroll into
view and previews when a photo is opened; both are cached locally. Videos
stream from the server, and originals are never downloaded.

### Automatic upload

The `immich.Upload` Buteo sync profile uploads new photos and videos from the
folders you select in the account settings. By default those are
`Pictures/Camera` and `Videos/Camera`. Other folders found on the phone,
Android storage and SD card are offered as well, and more can be added with a
folder picker.

- Only JPEG and HEIC/HEIF photos and videos are uploaded. RAW/DNG files,
  screenshots in other formats and camera apps' working files stay on the phone.
  Anything can still be sent through the Share menu.
- Subfolders are not included; each folder is selected on its own.
- Hidden folders and private app data, such as the Nextcloud app's local
  storage, are always excluded.
- Before uploading, the plugin asks the server which files it already has
  (by checksum), so nothing is uploaded twice.
- Optional settings: Wi-Fi only, and whether to include videos.
- Temporary server or proxy errors (such as 502 Bad Gateway) are retried a few
  times before the run stops; whatever is left is picked up by the next run.

### Share menu

The Transfer Engine plugin adds Immich to the Share menu. A shared file can
optionally be added to an album.

## Layout

| Directory | Contents |
|-----------|----------|
| `common/` | Shared library: API helpers, sign-in, upload, local database, folder rules |
| `settings/accounts/` | Account provider, services and the account UI (QML) |
| `settings/qml-plugin/` | `Immich.Accounts` QML module: login and upload folder selection |
| `buteo-plugins/` | `immich-images` (library sync) and `immich-upload` (backup) |
| `gallery-extension/` | Immich pages for the Gallery app |
| `transferengine-plugins/` | Share menu plugin |
| `rpm/` | Packaging |

## Installing

Download the RPMs for your phone's architecture (`aarch64` on most current
devices) from the [Releases](../../releases) page and install them, for
example:

```sh
devel-su pkcon install-local *.rpm
```

`sailfish-account-immich-features-all` pulls in every part. Then add the
account in **Settings › Accounts**.

Each published release is built by GitHub Actions
(`.github/workflows/release.yml`) for aarch64, armv7hl and i486 against
Sailfish OS 5.1, and the RPMs are attached to the release. The package version
is taken from the release tag (`v1.2.3` → `1.2.3`).

## Building

Build locally with the [Sailfish SDK](https://docs.sailfishos.org/Tools/Sailfish_SDK/):

```sh
mkdir build-aarch64 && cd build-aarch64
sfdk -c target=SailfishOS-5.1.0.11-aarch64 build ../
```

The RPMs end up in `build-aarch64/RPMS/`.

## License

BSD-3-Clause, see [LICENSES/BSD-3-Clause.txt](LICENSES/BSD-3-Clause.txt).
