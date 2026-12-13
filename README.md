# CrossInk-Bookorbit for the Xteink X4 Classic

This is my fork of [CrossInk-Bookorbit](https://github.com/agosez/CrossInk-Bookorbit), the e-reader firmware that syncs with a self-hosted [BookOrbit](https://github.com/bookorbit/bookorbit) library. I built it for my own Xteink X4 Classic. It keeps everything from CrossInk-Bookorbit and adds sync that copes with patchy Wi-Fi, a more useful sleep screen, reading forecasts and games.

![The sleep screen status line over a painting, over the book's cover, and with the Charge me box at low battery](docs/images/paw/sleep-status-preview.png)

_Simulator screenshots. Paintings by Vermeer and Bruegel (public domain); cover from Standard Ebooks (CC0)._

## What I added

- **Sync that keeps trying.** If Sync on Sleep can't reach your server (say you read on Wi-Fi the reader can't join), the reader wakes on a timer later and tries again, within hours you choose.
- **Sync on Wake.** Waking the reader syncs the book first, so it opens where you left off on another device.
- **Morning Sync.** At 4 in the morning the reader wakes, syncs and goes back to sleep, so it already opens where you stopped reading on another device the night before.
- **Sleep screen status line.** When it last synced, the battery, and how many days it has left, plus a "Charge me" box below 15%.
- **Reading forecasts.** Time left from your first page, and the date you'll finish the book in the status bar.
- **Games.** Wordle, Chess (eight levels), 2,400 Chess Puzzles, Texas Hold'em and Blackjack, all offline.

![The Games menu, Wordle, a Texas Hold'em hand and Blackjack](docs/images/paw/games-preview.png)

Settings, details and how each feature works are in [What I added](docs/my-additions.md).

## Install

1. Download the latest `.bin` from the [releases page](https://github.com/2004paw-creator/CrossInk-Bookorbit/releases).
2. On the reader, open **File Transfer**, open the address it shows in a browser, and upload the file.
3. On the reader, go to **Settings → System → SD Card Firmware Update** and pick the file.

After that, **Settings → System → Check for Updates** installs new releases over Wi-Fi. Every push to `main` builds one. Other ways to install, and how to go back to the original firmware, are in [Installation](docs/installation.md).

I build releases for the **X4 Classic only**, as it's the reader I have. The X3/X4 build leaves the games out, as they don't fit on those readers.

## More

- [What I added](docs/my-additions.md): my additions in full, and how I build and preview them
- [CrossInk-Bookorbit guide](docs/bookorbit-guide.md): BookOrbit setup, progress, highlight and bookmark sync, the catalog and the clock
- [BookOrbit Home](docs/bookorbit-home.md), [User Guide](docs/user-guide.md) and [Reader Features](docs/reader-features.md)
- [Changelog](CHANGELOG.md)
