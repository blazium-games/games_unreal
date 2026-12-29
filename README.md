# games_unreal

Unreal plugin `BlaziumGames` for [Blazium Games](https://blazium.games), a game publishing platform operated by Divine Games, Inc. It covers init, callbacks, the logged-on user, lobbies, a Steam ticket, bug reports, ownership, achievements, stats, events, presence, patch notices, items, and the dedicated server.

Download a release zip and copy the `BlaziumGames` folder to `Plugins/BlaziumGames`, then enable Blazium Games. Windows and Linux are the supported targets.

Browser support is experimental. We tested a packaged Unreal Engine 5.9.0 game in Edge using Epic’s Wasm target and Emscripten 6.0.10. The game sent one event and one chat message to a local test page. Unreal received one chat rejection. We haven’t verified builds for the older HTML5 or community WebGPU targets.

The plugin ships `blazium_api64.dll` and `blazium_api64.lib` in `Binaries/Win64`, and `libblazium_api.so` in `Binaries/Linux`, from the [sdk-v2.4.11](https://github.com/blazium-games/games_sdk/releases/tag/sdk-v2.4.11) release. The libraries have their own terms, the [SDK agreement](https://github.com/blazium-games/games_sdk/blob/main/SDK_AGREEMENT.txt). On Linux the library supports x86-64 systems with glibc 2.28 and the libstdc++ of GCC 8, or newer. Debian 10, Ubuntu 20.04 and RHEL 8 are the oldest that have both. The plugin loads the library from beside the game executable and talks to the Blazium launcher on the player's machine. The native client part of this plugin does not call `api.blazium.online`; the player session described under [Player sign-in without the launcher](#player-sign-in-without-the-launcher-220) does, over HTTPS, and needs no library. macOS has no player build of the library.

Put `game.blaze` beside the game executable. This plugin does not read or write that file.

```json
{
  "game_uid": "550e8400-e29b-41d4-a716-446655440000"
}
```

`game_uid` is the project id on blazium.games. Add `"mode": "standalone"` to sign players in through the library with no launcher, and `"persist": true` to keep that sign-in between runs. The library also reads `"require_consent"` and `"build_id"`, the id of this build for a start without the launcher. No other keys are allowed.

`UBlaziumSubsystem` ticks `RunCallbacks` while a client or dedicated-server session is open. Do not also call it every frame yourself. Blueprint nodes are in the Blazium category. Do not call client init and dedicated-server init in the same process.

`ReportBug` sends the in-game report. An empty build id and an empty screenshot path omit those parts. From the log text that you pass, the plugin removes the names of the user and the computer, the user's home folder, and the values of start options such as `-password` before it sends or stores it. Only whole words are removed. A name of two letters is removed only in the same capitals, and a name of one letter stays. So do `root`, `user` and `localhost`. Leave other personal data out of the text yourself. A screenshot must be a PNG, JPEG or WebP of up to 32 MiB, or 2 MiB in the browser, where it is sent to the play page. If it cannot be read or sent, the report goes without it and the returned JSON has `screenshot_missing` with the reason. The launcher checks where the picture is. Launchers newer than 0.2.70 take it from the temporary folder or from the `Saved` folder of a Shipping build. The plugin tells them where that folder is. This plugin does not proxy a Discord activity.

A push to `master` publishes `BlaziumGames-<version>.zip`. A `templates-*` tag is the engine host, not this library.

- Docs: [docs.blazium.games](https://docs.blazium.games) and the map [llms.txt](https://docs.blazium.games/llms.txt)
- Support: [blazium-games/support](https://github.com/blazium-games/support/issues). Status: [status.blazium.games](https://status.blazium.games)
- Guide: [Engines](https://docs.blazium.games/docs/engines)

## License

Licensed under the MIT License — see [LICENSE](LICENSE).

## Client

```cpp
FString Error;
const EBlaziumInitResult Result = FBlaziumApi::Get().InitClient(Error);
if (Result != EBlaziumInitResult::OK)
{
    return static_cast<int32>(Result);
}
if (!FBlaziumApi::Get().IsLoggedOn())
{
    FBlaziumApi::Get().ShutdownClient();
    return 1;
}
FBlaziumApi::Get().RunClientCallbacks();
const FString Uid = FBlaziumApi::Get().GetUserUid();
const FString Name = FBlaziumApi::Get().GetDisplayName();
const FString Username = FBlaziumApi::Get().GetUsername();
const FString Game = FBlaziumApi::Get().GetGameUid();
FBlaziumApi::Get().ShutdownClient();
```

Lobby, ICE, Steam ticket, and bug report return the JSON string the library returns. The plugin copies that string into an `FString` before it returns. For `CreateLobby`, an empty text uses the lobby type that is set for your game. `relay` or `scripted` is accepted only when it is that type, and the lobby server refuses every other text.

```cpp
const FString Lobby = FBlaziumApi::Get().CreateLobby(FString());
const FString Ticket = FBlaziumApi::Get().SignInWithSteamTicket(HexTicket);
const FString Bug = FBlaziumApi::Get().ReportBug(TEXT("player fell through the floor"), TEXT("1.0.0"), TEXT("Windows"), TEXT("x64"), FString(), TEXT("build-1"), FString());
```

In a browser, each call to `SendChat`, `SendAction`, `StartGame`, `SetReady` or `Kick` sends a new command. The page can reply after the function returns `TIMEOUT`. Do not retry automatically or poll by repeating the command. Call it again only when the player intends another action.

## Bug report form (2.8.0)

`Open Bug Form` shows a ready form where the player writes what happened. In C++:

```cpp
#include "BlaziumBugForm.h"

FBlaziumBugFormOptions Options;
Options.ExtraDetails = TEXT("checkpoint: bridge"); // optional, sent only with the technical details
UBlaziumBugForm::OpenBugForm(this, Options);
```

- Call `Init` first. The form works on Windows and Linux. On other systems and in the browser it says that this version of the game cannot send reports.
- It takes a picture of the game before it opens, and shows it. **The picture and the technical details are off until the player ticks them, and nothing is sent before the player presses Send.**
- The technical details are the level, the time, the engine, the operating system and its version, the window size, the language, your `ExtraDetails` and the last lines of the game's log, at most 64 KiB. What the engine writes before it has started is never sent, because it names the computer, the user, the hardware and the command line. In the lines after it the form removes the names of the computer and the user, home folders, IDs, network and email addresses, the options of web addresses, and what looks like a token or a password, also after a start option such as `-password`. It cannot know every format, so do not log passwords or personal data.
- When `ExtraDetails` has a text, the checkbox shows `DetailsNoteText`, which also names the note from the game.
- Without a connection the report stays on the device and is sent later: at the next start, after a sign-in or after another report. Up to five reports wait for up to seven days, and only for the player who wrote them. That works in a game that signs players in without the launcher. `SaveBugReport`, `SavedBugReports` and `ClearSavedBugReports` do the same for a form of your own.
- Mouse, keyboard and gamepad work. Escape or the right gamepad button first leaves the text, then closes the form. The game pauses while the form is open. Set `bPauseGame` to false for an online game.
- Change the colors, the font and every text in `FBlaziumBugFormOptions`. The default texts are in the namespace `BlaziumBugForm`, so the localization tools find them. Use a font with the letters of your languages.
- `OnAnswered` tells the game what happened to a report, and `OnClosed` when the form closes.

## Native crash reports on Windows x64 (2.12.0)

This feature is off by default. In a packaged game, call `Begin Native Crash Session` once after checking the project setting, the active player’s consent and their eligibility as an adult outside a class. Use the registered game and build IDs and a random local GUID for that player.

If the result is `Awaiting Decision`, call `Show Native Crash Form`. Bind `Check Permission` to confirm that the same player is still eligible and both the project and the player still allow reporting. The player chooses whether to send the report and whether to attach a reduced dump. Call `End Native Crash Session` before a player or permission change.

Unreal’s original files stay on the device. Configure any separate Unreal crash uploader independently. The manual bug form does not send native crashes. See the [Unreal guide](https://docs.blazium.games/docs/engines#unreal) and [Windows symbols](https://docs.blazium.games/docs/cli/symbols).

## Events

```cpp
FBlaziumApi::Get().RecordEvent(TEXT("level_complete"), TEXT("{\"score\":1200}"));
```

Register the event name for the game first. The second argument is optional: a JSON object of at most 4 KiB. On desktop, fields need the library of SDK 2.4.0 or newer. An older one returns `NOT_SUPPORTED` and nothing is sent.

`RecordStandardEvents(BuildId, DeviceUid)` records `session_start`. In a browser build it is sent without a player or device id, `BuildId` must be the build the page is running, and a repeated call in one run counts once. On desktop, leave `DeviceUid` empty: the library of SDK 2.4.0 makes its own random install id after the player agreed. With an older library all players then share one id.

In a browser build the page answers after the call has returned, so these two calls return `TIMEOUT` even when the event is accepted. Do not call `RecordEvent` again because of that: every call sends an event.

### Analytics and consent

```cpp
FBlaziumApi::Get().SetConsent(TEXT("{\"crashes\":true,\"errors\":true,\"performance\":true,\"usage\":true}"));
FBlaziumApi::Get().LevelComplete(TEXT("w1-3"), TEXT("{\"score\":120}"));
```

There are typed calls for levels, currencies, items, purchases, ads, errors and screens, also as Blueprint nodes. On desktop they need the library of SDK 2.4.0 or newer; an older one returns `sdk_too_old`.

With that library, set `"require_consent": true` in `game.blaze` (an older library refuses the file with this key), so that nothing is stored or sent before the player chose. Without it, events are sent until the player refuses. A refusal deletes the events that were not sent yet.

#### Sample level (2.8.0)

The level `Samples/AnalyticsSample` asks the player once, then sends `level_start` and `level_complete` with a score.

1. Set the game uid and the build id in **Project Settings > Plugins > Blazium Games**.
2. In the Content Browser settings, turn on **Show Plugin Content**. Open **Blazium Games Content > Samples > AnalyticsSample**.
3. Press Play, answer the question, then start and finish the level. The Output Log shows the answers of the service, and the events are in your dashboard under **Live events**.

The level was saved with Unreal 5.9 and does not open in an older version. There, place the actor **Blazium Analytics Sample** in an empty level. Its code is in `Source/BlaziumGames/Private/Samples`; copy it into your game and change it.

#### Android, iOS and macOS

There is no Blazium library for these platforms. From 2.6.0 the plugin sends the events itself:

- Enter the game uid and the id of this build in **Project Settings > Plugins > Blazium Games**, or call `ConfigureAnalytics(GameUid, BuildId)`. Until then each call answers `NOT_CONFIGURED`.
- Nothing is stored or sent before `SetConsent`. Turn **Require Consent** off only when you do not have to ask.
- Events wait in the game's `Saved/blazium-events` folder, at most 5 MiB and 7 days, and go again after a failed request.
- An event names the app version, platform, processor type, system version, Unreal version and language. It has a random id of this installation, and no serial number or advertising id.
- `DeleteMyData()` deletes everything on the device at once and asks the service to delete its part, again at the next start when it cannot be reached.

This code was built and tested in the Unreal 5.9 editor for Win64 only. No Android, iOS or macOS build was made here, so try it on a device before you rely on it.

#### Remote config and A/B tests

Settings that you publish on the **Remote config** page of the game reach the players without a new build. In C++ use `FBlaziumRemoteConfig`, in Blueprints the nodes under **Blazium > Remote Config**:

```cpp
FBlaziumRemoteConfig::Updated.AddLambda([]() { /* the values changed */ });
FBlaziumRemoteConfig::Fetch();                    // once, after InitClient or ConfigureAnalytics
const double Gold = FBlaziumRemoteConfig::GetNumber(TEXT("start_gold"), 100);
```

- `GetString`, `GetNumber`, `GetBool` and `GetJson` return your fallback until there is an answer, or when the value has another type. No call waits for the network.
- The values are asked for again every five minutes. The last answer is kept on the device for a start without network.
- It works without analytics consent. A player who accepted `usage` can also be in an A/B test, and each event then names the test and the version by itself. After a refusal the player gets the normal values.
- A setting or a test can also be meant for a group of players that you saved. A player gets the value of the group when they are signed in, accepted `usage` and confirmed to Blazium that they are 18 or older. Student accounts always get the normal values. The plugin asks for it by itself, with a short-lived token of the player. The values of a group are never saved on the device, and they end after a sign-out or a refusal. On Windows and Linux this needs the library of SDK 2.4.10 or newer, which is included, and an up-to-date launcher if the player signs in through it. With older ones the player gets the normal values.
- Windows and Linux need the library that came with this version of the plugin. With an older one `Fetch` returns `sdk_too_old` and each value is your fallback.
- On Windows and Linux the launcher tells the library which build runs. If your game also starts without the launcher, put `"build_id"` into `game.blaze` or call `RecordStandardEvents` with the build id first. Without a build id `Fetch` returns `missing_build`.
- Two names that differ only in capital letters are one value in Unreal.

#### Custom metrics

`FBlaziumMetrics` measures numbers of your own, such as shots fired or a loading time, and compares them between builds on the **Metrics** page. In Blueprints use the nodes under **Blazium > Metrics**. It is off until you turn it on:

```cpp
FBlaziumMetrics::Enable(TEXT("<game_uid>"), TEXT("<build_id>"));
FBlaziumApi::Get().SetConsent(TEXT("{\"crashes\":false,\"errors\":false,\"performance\":true,\"usage\":true}"));   // after you asked the player
FBlaziumMetrics::SetAttributes(TEXT("{\"difficulty\":\"hard\"}"));

FBlaziumMetrics::Count(TEXT("shots_fired"), 1, TEXT("count"), TEXT("{\"weapon\":\"bow\"}"));
FBlaziumMetrics::Gauge(TEXT("enemies_alive"), 12);
FBlaziumMetrics::Distribution(TEXT("level_load_time"), 840, TEXT("ms"));
```

- `Count` adds up, `Gauge` is a level that goes up and down, and `Distribution` gives you percentiles. A metric keeps the kind and the unit it was first sent with.
- Attributes are text, numbers, `true` or `false`, up to 8 for each metric. Use a few fixed values, and never a name, an email or an account ID.
- Values are added up on the device and sent every 5 minutes, and when the player leaves the app. What could not be sent waits in the game's `Saved` folder for up to 7 days. `FBlaziumMetrics::Flush()` sends at once.
- Nothing is kept or sent before the player accepts `performance`. A refusal deletes what waits. On Windows and Linux call `SetConsent` at each start, because the plugin cannot read the choice that the library saved.
- A call returns `false` when the value is not counted. The Output Log says why, once for each reason (category `LogBlaziumMetrics`).
- To count devices, the random id of the installation goes along on Android, iOS and macOS when the player accepts `usage`. On Windows and Linux the number of devices stays 0, so the comparison of two builds answers `not_enough_data` when only those systems send.
- It works in the editor, where values are marked as editor runs. It does not work in a browser game.

#### Sessions

Turn on **Automatic Session** in the same settings to start the session with the game and end it with the game. It is off, because your game may already call `StartSession` and `EndSession`. On Android, iOS and macOS the plugin also sends what waits when the player leaves the app, and starts a new session after 30 minutes away.

#### Play session consent in Blueprints

On Windows and Linux, initialize the client first. On Android, iOS and macOS, configure analytics with the game and build IDs. Leave **Require Consent** on.

1. Show the exact string from **Get Play Session Consent Text** beside an unchecked option. Save the displayed string so the answer refers to the words the player actually saw.
2. When the player answers, pass that string and their choice to **Set Play Session Consent**. A changed prompt cannot grant permission. A refusal turns off usage. Use **Set Consent** separately for the other choices.
3. With manual sessions, call **Start Session** if no session is running and **End Session** on a normal exit. The plugin supplies the current map name. An approved session reports the level once a minute while the game is active.

A plain usage choice in **Set Consent** cannot grant play sessions. A killed run is reported only if that run had permission. The bundled Windows and Linux libraries support this from SDK 2.4.11. An older library returns `sdk_too_old` for approval and logs a warning once. Do not substitute a plain usage choice for approval.

#### Browser

In a browser build the page has one choice, `usage`, and one player group. A refusal of error events is kept in the browser. Call `SetConsent` at each start anyway: a browser can block storage, and then the refusal counts only until the page is reloaded.

### Test mode

Test mode is on in the Unreal editor and off in a packaged game. `RecordEvent`, `RecordStandardEvents` and the typed calls such as `LevelStart` then send the event at once, marked as a test, and the Output Log shows what the service says about it (category `LogBlaziumTest`):

```
[Blazium test] level_1: accepted.
[Blazium test] level_complete: accepted, but level_complete has no field scroe. Did you mean score?
```

Set the game and any registered build of it in **Project Settings > Plugins > Blazium Games**, which saves them in `Config/DefaultGame.ini`:

```ini
[BlaziumGames]
GameUid=<game_uid>
BuildId=<build_id>
```

`TestGameUid` and `TestBuildId` name another game or build for test mode only.

No launcher, sign-in or library is needed. Without the two values the event goes the normal way, and the log says so once. `TestMode=False` turns test mode off.

### Launches that count for the store

The [launch health](https://docs.blazium.games/docs/crash-reporting#launches-that-count-for-the-store) on a store page counts signed-in players only. Record the launch once per run, when your first screen is up:

```cpp
UBlaziumPlayerSession* Session = GetGameInstance()->GetSubsystem<UBlaziumPlayerSession>();
Session->RecordLaunch(TEXT("<build_id>"), InstallId, static_cast<int32>((FPlatformTime::Seconds() - GStartTime) * 1000), bPlayerAgreed);
```

- `bPlayerAgreed` is the player's own yes to analytics. Nothing is sent when it is `false` or when nobody is signed in.
- `InstallId` is a random id that you keep on the device, such as `FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower()` in your save game. Delete it when the player withdraws the yes.
- Set `Session->OnLaunchRecorded` to learn if the launch counts. The player must hold the game, have a confirmed account and not work on it.
- In the editor with test mode on, it is sent as a test and never counts.
- An in-page browser build has no session of its own, so it sends nothing.

## Chat in browser lobbies

Bind to `OnLobbyChatRejected` on the Blazium subsystem. When the page SDK supports `onLobbyChatRejected`, the event gives you JSON with `request_id`, `code` and `message`. The player is still in the lobby. A successful send only confirms that the socket accepted the message. The server can refuse it later, including when chat is off in class projects. The game keeps the most recent 64 notices between ticks. Existing page listeners continue to receive `lobby.message`. Desktop builds have no native lobby chat transport.

## Scripted API

`FBlaziumApi::Get().RequestToken(TEXT("sapi"))` asks the host for a short-lived token for this game only. The plugin never mints a token and never reads the login token. The Blueprint node **Call Logic** (`UBlaziumSapi`) calls `https://sapi.blazium.online/v1/{game_uid}/{logic}` with that token, retries a 429 or 503 with the same `Idempotency-Key`, and asks for a fresh token once after a 401. A 503 that our host turned into a 504 is retried too. Any other 504 is not, because the script may already have changed something. Its **On Success** and **On Failure** pins give the status, the body, and the error key. Tick **Anonymous** for logic marked `auth = anonymous`. The audience `lobby` is also available from `RequestToken`. A token is not a Blueprint value, so it is not exposed to Blueprint. Never log or save one. This needs `blazium_api64.dll` or `libblazium_api.so` from SDK 2.1.0 or newer, such as the bundled one; an older library returns `sdk_too_old`.

```cpp
UBlaziumSapi* Call = UBlaziumSapi::CallLogic(this, TEXT("score_submit"), TEXT("POST"), TEXT("{\"score\":10}"), false);
Call->OnSuccess.AddDynamic(this, &AMyActor::HandleSapiDone);
Call->OnFailure.AddDynamic(this, &AMyActor::HandleSapiDone);
Call->Activate();
```

## Player sign-in without the launcher (2.2.0)

`UBlaziumPlayerSession` (a `UGameInstanceSubsystem`) signs a player in on any platform the plugin builds for, with the HTTP and Json modules only: no native library, no launcher, no `game.blaze`. Call **Configure** with the game uid, then **Restore Saved** and, if nobody is signed in, **Start Sign In**. While the state is Waiting, show `GetLoginUrl()` as a link or QR code (or `GetUserCode()` with `GetVerificationUrl()` on a console). `OnStateChanged` fires on each change. From C++ call `GetToken(TEXT("sapi"), ...)` for a scoped token, `GetChatAccess(...)` for the Blazium IRC host and a ten minute password, and `RefreshIfDue()` from a timer.

When no native client is loaded, `UBlaziumSapi` (**Call Logic**) uses the active player session on its own. A game that runs both in and out of the launcher needs no change.

The session is a bearer for the player's account, so the default store never puts it in the game's `Saved` folder. On Windows it is sealed to the Windows user with DPAPI. On Linux, macOS and iOS it is an owner-only (`0600`) file in an owner-only `blazium` folder of the user's cache folder (`$XDG_CACHE_HOME` or `~/.cache` on Linux, `~/Library/Caches` on macOS and iOS, which their backups skip). Android and consoles have no default store, so the session lasts one run there: set `LoadSavedSession`, `SaveSession` and `ClearSavedSession` to the Keystore or the console's protected save data. `Configure` deletes the plain-text `Saved/Blazium/session-<game uid>.txt` that earlier versions wrote. `FBlaziumPlayerVerifier` checks a `server` token on a dedicated server with the game's server key. `BlaziumGames.uplugin` allows more platforms in 2.2.0 for this reason. This code compiles in the Unreal 5.9 editor for Win64. The sign-in itself has not been run in Unreal here, and no other version or platform was built, so try it in your project before you rely on it.

## Dedicated server

```cpp
FString Error;
const EBlaziumInitResult Result = FBlaziumApi::Get().InitServer(27015, TEXT("1.0.0"), Error);
if (Result != EBlaziumInitResult::OK)
{
    return static_cast<int32>(Result);
}
FBlaziumApi::Get().ServerLogOn();
const FString ServerId = FBlaziumApi::Get().GetServerId();
const FString Progress = FBlaziumApi::Get().ServerProgressRead(TEXT("server-key"), TEXT("player-uid"));
FBlaziumApi::Get().ShutdownServer();
```
