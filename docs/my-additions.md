# What I added, in detail

The full description of what I added on top of [CrossInk-Bookorbit](https://github.com/agosez/CrossInk-Bookorbit). The [README](../README.md) has the short version.

## Sync that keeps trying (ESP32-S3 boards)

- **Retry a failed Sync on Sleep.** If the reader couldn't reach the BookOrbit server when it went to sleep (for example on eduroam, which it can't join), it wakes on a timer and tries again. Settings live in **Settings → System → Device**:
  - **Retry Sleep Sync**: on or off.
  - **Retry Every (min)**: the interval.
  - **Retry From (hour)** and **Retry Until (hour)**: the hours of the day to try in, e.g. 15–20 when you are usually home.
  - **Retry Attempts**: the most tries after one failed sync.
- **It only retries when there is something to send.** The book must have moved on since its last successful sync, the battery must be above 15%, and Sync on Sleep must be on.
- **Each retry is a silent wake.** The reader goes back to sleep as soon as the try is done, and only the sleep screen's status line changes.

## Sync on Wake

- **Pick up where your other device left off.** With **Settings → System → BookOrbit Sync → Sync on Wake** on, waking the reader into your book syncs it with BookOrbit before the page shows. If you read further on another device, the book opens there. If this reader is further along, its position is sent to the server.
- **No questions asked.** It joins a saved Wi-Fi network on its own, without the network picker, and follows the Smart sync rules. The book opens by itself afterwards, even when the sync fails. Only a conflict those rules can't settle still shows the choice screen.
- **It is skipped** when the last sync attempt was under 10 minutes ago (for example the Sync on Sleep you just did), when the battery is below 10% with no charger, and when no Wi-Fi network is saved.
- **The cost.** Out of range of every saved network, a wake can wait up to about 17 seconds before the book opens; the 10-minute rule keeps that to once per 10 minutes. It is off by default.

## Morning Sync (ESP32-S3 boards)

- **Wake up to the right page.** Sync on Sleep sends this reader's progress, but nothing fetches what you read later on another device until you wake the reader. With **Settings → System → Morning Sync** on (the default), the reader wakes on a timer every night, syncs the open book behind the sleep screen and goes back to sleep. In the morning the book opens where the other device left it.
- **When.** **Morning Sync At (hour)** sets the hour, 4 by default. If that sync can't reach the server, it tries again every hour, four tries in all (4, 5, 6 and 7 by default). A sync that gets through ends the night. It never leaves a choice for later: if both readers moved, whichever got further wins (only going back on purpose needs a manual sync). It skips the night only below 5% battery when not charging.
- **It is skipped** when no book is open, no Wi-Fi network is saved, the battery is below 15% with no charger, or the reader doesn't know the time yet (it learns it at every sync).
- **The cost.** One sync a night, about 0.05% of a charge. It is off by default.
- **Next to the retries.** A pending sleep sync retry and the morning sync share the reader's wake-up timer; whichever is due first wakes it. A morning sync that gets through also ends the retries, as it sent what they were waiting to send.

## Sleep screen status line

![The sleep screen status line over a painting, over the book's cover, and with the Charge me box at low battery](images/paw/sleep-status-preview.png)

_Simulator screenshots. Paintings by Vermeer and Bruegel (public domain); cover from Standard Ebooks (CC0)._

- **When it last synced.** The line shows "Synced 17:42", or "Not synced since yesterday 08:10" when a sync with new progress failed. It is redrawn after every background sync, so it shows the latest attempt. The redraw starts with a black-and-white refresh, so a cover keeps its contrast through many retries instead of fading a little with each one.
- **Battery and days left.** The days-left estimate comes from how fast the battery has really been going down since the last charge.
- **Charge me.** Below 15% a black box is added, so you notice before you leave the house.
- **Settings.** Turn it on or off in **Settings → Display → Sleep → Sync & Battery Line**. The days left is also available as a reader status bar item, **Battery (days left)**.

## Reading forecasts

- **Time left from your first page.** A book you haven't read on the device yet starts from your device-wide reading pace, instead of showing nothing until it has its own.
- **"Done" date in the status bar.** The **Finish Date** item shows when you will finish the book at your recent daily reading time: "done today", "done tomorrow", "done Thu" or "done 19 Dec".

## Games

![The Games menu, Wordle, a Texas Hold'em hand and Blackjack](images/paw/games-preview.png)

![Chess against the computer, the game menu, and two chess puzzles](images/paw/chess-preview.png)

On the Home menu under **Games**. None of them use Wi-Fi.

- **Wordle.** Unlimited English games, with 1,556 common answers and the 8,636-word ENABLE list for guesses. You type on an on-screen keyboard, and ruled-out letters fade.
- **Chess.** Play the computer at eight levels, from beginner to strong club player, as White, Black or a random side.
  - Pick a piece and then its square with the buttons.
  - Take back a move, flip the board or resign from the menu.
  - Games are saved after every move.
- **Chess Puzzles.** 2,400 puzzles from the [Lichess puzzle database](https://database.lichess.org/#puzzles) (CC0), rated 500 to 2,700.
  - They are matched to a puzzle rating that rises and falls with your results.
  - The menu has hints, the solution and skip.
- **Texas Hold'em.** No-limit poker against three bots with different styles (tight, aggressive and loose). Blinds double every ten hands.
- **Blackjack.** Six decks, the dealer stands on soft 17, blackjack pays 3 to 2, and you can double and split once.

The card, chess and word logic lives in `src/games/` with unit tests in `test/games/`. The chess engine is a 0x88 alpha-beta searcher checked against the standard perft counts. It runs on its own FreeRTOS task, so the screen stays responsive while it thinks.

## Diagnostics

- **Battery log.** The X4 Classic build writes `/battery_log.csv` on the SD card: one line per boot, sleep and wake, with the battery level and what woke the reader (`SleepSyncRetry` for a retry, `MorningSync` for a morning sync). It is there to check what the sync retries cost in battery.

## Building and previewing

- **Building.** `pio run -e x4-classic` builds the firmware. `pio run -e x4-classic-simulator -t run_simulator` runs it on a computer; see [docs/simulator.md](./simulator.md) and `platformio.local.example.ini`.
- **Releases.** `.github/workflows/paw-release.yml` builds and publishes a release on every push to `main`. Versions look like `2.0.0+bookorbit.2003`.
- **Changes.** I list all my changes in [CHANGELOG.md](../CHANGELOG.md).
