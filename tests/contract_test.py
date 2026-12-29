from pathlib import Path
import hashlib
import re
import sys

# Keep this list aligned with games_sdk/public/blazium/blazium_api_flat.h (sdk-v2.4.11).
SYMBOLS = [
    "BlaziumAPI_InitFlat",
    "BlaziumAPI_Shutdown",
    "BlaziumAPI_RunCallbacks",
    "BlaziumAPI_IBlaziumUser_BLoggedOn",
    "BlaziumAPI_IBlaziumUser_GetUserUid",
    "BlaziumAPI_IBlaziumUser_GetDisplayName",
    "BlaziumAPI_IBlaziumUser_GetAvatarUrl",
    "BlaziumAPI_IBlaziumUser_GetUsername",
    "BlaziumAPI_IBlaziumUser_GetGameUid",
    "BlaziumGameServer_InitFlat",
    "BlaziumGameServer_Shutdown",
    "BlaziumGameServer_RunCallbacks",
    "BlaziumGameServer_LogOn",
    "BlaziumGameServer_LogOff",
    "BlaziumGameServer_BLoggedOn",
    "BlaziumGameServer_GetServerId",
    "BlaziumAPI_CreateLobby",
    "BlaziumAPI_JoinLobby",
    "BlaziumAPI_LobbyStatus",
    "BlaziumAPI_FetchIce",
    "BlaziumAPI_LobbySeat",
    "BlaziumAPI_LeaveLobby",
    "BlaziumAPI_RequestToken",
    "BlaziumAPI_ForgetTokens",
    "BlaziumAPI_StartLogin",
    "BlaziumAPI_LoginState",
    "BlaziumAPI_CancelLogin",
    "BlaziumAPI_Logout",
    "BlaziumAPI_ExportSession",
    "BlaziumAPI_RestoreSession",
    "BlaziumGameServer_VerifyPlayer",
    "BlaziumAPI_SignInWithSteamTicket",
    "BlaziumAPI_GetSteamId",
    "BlaziumAPI_GetSteamExpires",
    "BlaziumAPI_ReportBug",
    "BlaziumAPI_ReportInGameBug",
    "BlaziumAPI_SaveBugReport",
    "BlaziumAPI_SavedBugReports",
    "BlaziumAPI_ClearSavedBugReports",
    "BlaziumAPI_BugNotices",
    "BlaziumAPI_AckBugNotices",
    "BlaziumAPI_Ownership",
    "BlaziumAPI_UnlockAchievement",
    "BlaziumAPI_SetStat",
    "BlaziumAPI_RecordEvent",
    "BlaziumAPI_RecordStandardEvents",
    "BlaziumAPI_Progress",
    "BlaziumAPI_SetPresence",
    "BlaziumAPI_PatchNotices",
    "BlaziumAPI_AckPatchNotices",
    "BlaziumAPI_TransferItem",
    "BlaziumAPI_SocketItem",
    "BlaziumAPI_UnsocketItem",
    "BlaziumAPI_SetItemStats",
    "BlaziumAPI_UseItem",
    "BlaziumGameServer_UnlockAchievement",
    "BlaziumGameServer_SetStat",
    "BlaziumGameServer_RecordEvent",
    "BlaziumAPI_ServerProgressRead",
    "BlaziumAPI_TrackEvent",
    "BlaziumAPI_LevelStart",
    "BlaziumAPI_LevelComplete",
    "BlaziumAPI_LevelFail",
    "BlaziumAPI_CurrencyEarned",
    "BlaziumAPI_CurrencySpent",
    "BlaziumAPI_ItemAcquired",
    "BlaziumAPI_ItemUsed",
    "BlaziumAPI_Purchase",
    "BlaziumAPI_AdEvent",
    "BlaziumAPI_ErrorEvent",
    "BlaziumAPI_Screen",
    "BlaziumAPI_SetGlobalFields",
    "BlaziumAPI_SetPlayerGroup",
    "BlaziumAPI_StartSession",
    "BlaziumAPI_EndSession",
    "BlaziumAPI_SetConsent",
    "BlaziumAPI_FlushEvents",
    "BlaziumAPI_ResetInstallId",
    "BlaziumAPI_DeleteMyData",
    "BlaziumAPI_FetchRemoteConfig",
    "BlaziumAPI_RemoteConfig",
    "BlaziumAPI_SetConsentForText",
    "BlaziumAPI_SetScene",
    "BlaziumAPI_SetUserDir",
]

# The player library from the sdk-v2.4.11 release of games_sdk. Copy new files from a release after
# checking its SHA256SUMS.txt, and update these hashes and the version in README.md.
LIBRARY = {
    "Binaries/Win64/blazium_api64.dll": "d44992c4a89700528eef611f847e106bea8652e3c8c47bab598efb230055a30a",
    "Binaries/Win64/blazium_api64.lib": "52d6157c7b6e6580ededfdf3f8560ccec578bbe2b1ec542fecf93c1e79036d9b",
    "Binaries/Linux/libblazium_api.so": "caff06eefda62a5999ad05cfa2e381350f6f4fe703094b8b0a095aebe984b472",
}

# BuildPlugin filters out native dependencies outside Binaries/ThirdParty by default.
rules = Path("Config/FilterPlugin.ini").read_text(encoding="utf-8").splitlines()
if not rules or rules[0] != "[FilterPlugin]" or set(rules[1:]) != {"/" + path for path in LIBRARY}:
    sys.exit("BuildPlugin must include exactly the verified native SDK libraries")

for file, want in LIBRARY.items():
    data = Path(file).read_bytes()
    if hashlib.sha256(data).hexdigest() != want:
        sys.exit(f"{file} is not the recorded library")
    lacks = [name for name in SYMBOLS if name.encode() + b"\0" not in data]
    if lacks:
        sys.exit(f"{file} lacks " + ", ".join(lacks))

root = Path("Source")
files = list(root.rglob("*.h")) + list(root.rglob("*.cpp"))
if not files:
    print("no plugin sources")
    sys.exit(1)
text = "\n".join(path.read_text(encoding="utf-8") for path in files)
missing = [name for name in SYMBOLS if name not in text]
if missing:
    print("missing exports: " + ", ".join(missing))
    sys.exit(1)

header = Path("../games_sdk/public/blazium/blazium_api_flat.h")
if header.is_file():
    found = re.findall(r"S_CALLTYPE\s+([A-Za-z0-9_]+)\s*\(", header.read_text(encoding="utf-8"))
    # The callback setters are for hosts that cannot poll; the plugin polls with RunCallbacks.
    found = [name for name in found if name not in ("BlaziumAPI_SetConnectionCallback", "BlaziumAPI_SetUserChangedCallback")]
    if found != SYMBOLS:
        print("flat header exports differ from the contract list")
        print("header: " + ", ".join(found))
        sys.exit(1)

api = Path("Source/BlaziumGames/Private/BlaziumApi.cpp").read_text(encoding="utf-8")
if "GetDllHandle(Name)" in api or 'TEXT("blazium_api64")' in api:
    print("native library must load from the plugin binaries directory")
    sys.exit(1)
if "FPaths::Combine" not in api or "ProjectPluginsDir" not in api:
    print("native library path is not pinned to the plugin")
    sys.exit(1)
if "IPluginManager::Get().FindPlugin" not in api:
    print("loader ignores an engine-installed plugin")
    sys.exit(1)
if "libblazium_api.dylib" in api:
    print("macOS player library is not shipped")
    sys.exit(1)
if "is missing (%s)" not in api:
    print("error does not include the path that was checked")
    sys.exit(1)
build = Path("Source/BlaziumGames/BlaziumGames.Build.cs").read_text(encoding="utf-8")
if "RuntimeDependencies.Add" not in build or "blazium_api64.dll" not in build or "libblazium_api.so" not in build:
    print("packaging does not stage the native library")
    sys.exit(1)
if "libblazium_api.dylib" in build:
    print("packaging stages a macOS library that is not shipped")
    sys.exit(1)
subsystem = Path("Source/BlaziumGames/Private/BlaziumSubsystem.cpp").read_text(encoding="utf-8")
if "GCallbackOwner" not in subsystem:
    print("native callbacks must run once for the process")
    sys.exit(1)

sapi_h = Path("Source/BlaziumGames/Public/BlaziumSapi.h").read_text(encoding="utf-8")
sapi_cpp = Path("Source/BlaziumGames/Private/BlaziumSapi.cpp").read_text(encoding="utf-8")
for needle in ("UBlueprintAsyncActionBase", "CallLogic", "ValidLogic", "MaxBodyBytes"):
    if needle not in sapi_h:
        print("Scripted API client is missing " + needle)
        sys.exit(1)
if 'RequestToken(TEXT("sapi"))' not in sapi_cpp:
    print("Scripted API client must ask the host for a sapi token")
    sys.exit(1)
for banned in ("steam_token", "GetSteamId", "GetSteamExpires", "SignInWithSteamTicket"):
    if banned in sapi_cpp:
        print("Scripted API client must not read login material: " + banned)
        sys.exit(1)
if (
    "FBlaziumSapiRules::MayRetry(Status, OriginalStatus)" not in sapi_cpp
    or '(Status == 504 && OriginalStatus == TEXT("503"))' not in sapi_cpp
):
    print("Scripted API may repeat a 504 only when it stands for a 503")
    sys.exit(1)
if "Idempotency-Key" not in sapi_cpp or "ForgetTokens" not in sapi_cpp:
    print("Scripted API client must keep one Idempotency-Key and refresh the token once after a 401")
    sys.exit(1)
if '"HTTP"' not in build:
    print("the HTTP module is not a dependency")
    sys.exit(1)
bp = Path("Source/BlaziumGames/Public/BlaziumBlueprintLibrary.h").read_text(encoding="utf-8")
# A token or a session is a secret for C++ only: no Blueprint function, value or event may carry one.
SECRET = r"(?!ForgetTokens\b)\w*(?:Token|Jwt|Secret|ExportSession|ChatAccess)\w*|Session"
for header in sorted(Path("Source/BlaziumGames/Public").glob("*.h")):
    text = re.sub(r"//[^\n]*", "", header.read_text(encoding="utf-8"))
    exposed = re.findall(r"UFUNCTION\((?:[^()]|\([^()]*\))*\)\s*([^;{]*?\w+)\s*\([^;{]*\)[^;{]*(\{[^}]*\})?", text)
    exposed += [(value, "") for value in re.findall(r"UPROPERTY\([^)]*Blueprint[^)]*\)\s*([^;=]*)", text)]
    exposed += [(value, "") for value in re.findall(r"DECLARE_DYNAMIC\w*\(([^;]*)\);", text)]
    if "BlueprintCallable" in text and not exposed:
        sys.exit(f"no Blueprint functions found in {header.name}")
    for declared, body in exposed:
        if re.search(rf"\b(?:{SECRET})\b", declared) or re.search(rf"return\s+(?:{SECRET})\s*;", body):
            sys.exit(f"{header.name}: a token or session must not be a Blueprint value: {declared.strip()}")
bp_cpp = Path("Source/BlaziumGames/Private/BlaziumBlueprintLibrary.cpp").read_text(encoding="utf-8")
if re.search(r"\b(?:RequestToken|ExportSession|GetToken|GetChatAccess)\s*\(", bp_cpp):
    sys.exit("a Blueprint function returns a token or session")
for name in ("RequestToken", "ExportSession"):
    if f"FString FBlaziumApi::{name}(" not in api:
        sys.exit("missing C++ call " + name)
for name in (
    "ForgetTokens",
    "StartLogin",
    "LoginState",
    "CancelLogin",
    "Logout",
    "RestoreSession",
    "SetDiscordApplicationId",
    "SendAction",
    "StartGame",
    "SetReady",
    "Kick",
    "SendChat",
    "GetLobbyData",
):
    if name not in bp:
        print("missing blueprint node " + name)
        sys.exit(1)

player_h = Path("Source/BlaziumGames/Public/BlaziumPlayerSession.h").read_text(encoding="utf-8")
player_cpp = Path("Source/BlaziumGames/Private/BlaziumPlayerSession.cpp").read_text(encoding="utf-8")
for needle in ("UBlaziumPlayerSession", "StartSignIn", "GetLoginUrl", "GetUserCode", "RestoreSaved", "FBlaziumPlayerVerifier", "FBlaziumSessionRules"):
    if needle not in player_h:
        print("player session is missing " + needle)
        sys.exit(1)
for needle in ("/api/v1/session", "/public/token/refresh", "/private/logout", "/tokens", "/server/verify-player", "X-Server-Key", "RefreshDue"):
    if needle not in player_cpp:
        print("player session does not call " + needle)
        sys.exit(1)
if "UFUNCTION" in player_h and "GetToken" in player_h.split("void GetToken")[0].split("UFUNCTION")[-1]:
    print("a token must not be a Blueprint value")
    sys.exit(1)
if "ExportSession" in "".join(line for line in player_h.splitlines() if "UFUNCTION" in line):
    print("the session must not be a Blueprint value")
    sys.exit(1)
if "UE_LOG" in player_cpp:
    print("the player session must not log; it handles secrets")
    sys.exit(1)
if "BlaziumPlayerSession" not in sapi_cpp or "SendWithToken" not in sapi_cpp:
    print("the Scripted API client does not use the player session")
    sys.exit(1)
if '"Json"' not in build:
    print("the Json module is not a dependency")
    sys.exit(1)

# In-page web backend. The DLL export list above is unchanged.
web_cpp = Path("Source/BlaziumGames/Private/BlaziumWebBackend.cpp").read_text(encoding="utf-8")
# A browser game can use chat without a native session or metrics.
tick_gate = subsystem.split("bool UBlaziumSubsystem::IsTickable() const", 1)[1].split("return Api.IsClientSession()", 1)[0]
if "HasTickContext(this)" not in tick_gate or "IsListeningForChat()" not in tick_gate:
    sys.exit("browser chat alone must enable the game instance tick")
if 'Method == TEXT("lobby.chat")' not in web_cpp or "bListeningForChat = true;" not in web_cpp:
    sys.exit("a browser chat request must enable rejection delivery")
if "StopListeningForChat();" not in subsystem or "BlaziumWeb_ResetChatRejections();" not in subsystem:
    sys.exit("shutting down a world must release its chat listener")
rows = re.findall(
    r'\{\s*TEXT\("([^"]+)"\)\s*,\s*EBlaziumWebRoute::(\w+)\s*,\s*TEXT\("([^"]*)"\)\s*\}',
    web_cpp,
)
found = {}
for name, kind, call in rows:
    if name in found:
        print("duplicate web dispatch name " + name)
        sys.exit(1)
    found[name] = (kind, call)
expected = {
    "CallLogic": ("Call", "sapi.call"),
    "CreateLobby": ("Call", "lobby.token"),
    "JoinLobby": ("Call", "lobby.token"),
    "LobbyStatus": ("Call", "lobby.config"),
    "LobbySeat": ("Call", "lobby.config"),
    "FetchIce": ("Call", "lobby.iceServers"),
    "LeaveLobby": ("Call", "lobby.forget"),
    "SendAction": ("Call", "lobby.send"),
    "StartGame": ("Call", "lobby.start"),
    "SetReady": ("Call", "lobby.ready"),
    "Kick": ("Call", "lobby.kick"),
    "SendChat": ("Call", "lobby.chat"),
    "GetLobbyData": ("Call", "lobby.data"),
    "SignInWithSteamTicket": ("Unsupported", ""),
    "GetSteamId": ("Unsupported", ""),
    "GetSteamExpires": ("Unsupported", ""),
    "ServerInit": ("Unsupported", ""),
    "ServerShutdown": ("Unsupported", ""),
    "ServerLogOn": ("Unsupported", ""),
    "ServerLogOff": ("Unsupported", ""),
    "IsServerLoggedOn": ("Unsupported", ""),
    "GetServerId": ("Unsupported", ""),
    "ServerUnlockAchievement": ("Unsupported", ""),
    "ServerSetStat": ("Unsupported", ""),
    "ServerRecordEvent": ("Unsupported", ""),
    "ServerProgressRead": ("Unsupported", ""),
    "VerifyPlayer": ("Unsupported", ""),
    "StartLogin": ("Call", "auth.promptSignIn"),
    "LoginState": ("Call", "auth.getState"),
    "RestoreSession": ("Call", "auth.getState"),
    "CancelLogin": ("Unsupported", ""),
    "Logout": ("Call", "auth.logout"),
    "ReportBug": ("Call", "bugs.report"),
    "BugNotices": ("Call", "bugs.notices"),
    "AckBugNotices": ("Call", "bugs.ack"),
    "Ownership": ("Call", "player.ownership"),
    "UnlockAchievement": ("Call", "player.achievement"),
    "SetStat": ("Call", "player.stat"),
    "RecordEvent": ("Call", "player.event"),
    "RecordStandardEvents": ("Call", "player.events"),
    "TrackEvent": ("Call", "analytics.track"),
    "SetGlobalFields": ("Call", "analytics.setGlobalFields"),
    "SetPlayerGroup": ("Call", "analytics.setPlayerGroup"),
    "StartSession": ("Call", "analytics.startSession"),
    "EndSession": ("Call", "analytics.endSession"),
    "SetUsageFromWindowV2": ("Call", "analytics.setConsentFromWindow"),
    "SetPlayScene": ("Call", "analytics.setScene"),
    "SetConsent": ("Call", "analytics.setConsent"),
    "FlushEvents": ("Call", "analytics.flush"),
    "ResetInstallId": ("Call", "analytics.resetInstallId"),
    "DeleteMyData": ("Call", "analytics.deleteMyData"),
    "FetchRemoteConfig": ("Call", "config.configure"),
    "RefreshRemoteConfig": ("Call", "config.refresh"),
    "RemoteConfig": ("Call", "config.getAll"),
    "Progress": ("Call", "player.progress"),
    "SetPresence": ("Call", "social.setPresence"),
    "PatchNotices": ("Call", "patches.notices"),
    "AckPatchNotices": ("Call", "patches.ack"),
    "TransferItem": ("Call", "player.transfer"),
    "RequestChat": ("Call", "chat.token"),
    "ExportSession": ("Unsupported", ""),
    "RequestToken": ("Token", ""),
    "ForgetTokens": ("Local", ""),
    "GetToken": ("Token", ""),
}
if found != expected:
    print("web dispatch table mismatch")
    missing = sorted(set(expected) - set(found))
    extra = sorted(set(found) - set(expected))
    differ = sorted(name for name in set(expected) & set(found) if found[name] != expected[name])
    if missing:
        print("missing " + ", ".join(missing))
    if extra:
        print("extra " + ", ".join(extra))
    if differ:
        print("differ " + ", ".join(differ))
    sys.exit(1)
if 'return Audience == TEXT("sapi") || Audience == TEXT("lobby");' not in web_cpp:
    print("web audiences must be only sapi and lobby")
    sys.exit(1)
if ".discordsays.com/.proxy/blazium/token" not in web_cpp or 'TEXT("/blazium/token")' not in web_cpp or "NO_HOST" not in web_cpp:
    print("web token url is not the play proxy")
    sys.exit(1)
record = api.split("FString FBlaziumApi::RecordEvent(", 1)[1].split("FString FBlaziumApi::Progress()", 1)[0]
if 'TEXT("name")' in record or "Get().RecordEvent(Name, FieldsJson)" not in record or "Get().RecordStandardEvents(BuildId)" not in record:
    print("web events do not use the event message")
    sys.exit(1)
# The page keeps the player's choice only for its analytics calls, so no typed event may use player.event.
typed = api.split("FString FBlaziumApi::TrackEvent(", 1)[1]
if "Get().RecordEvent(" in typed or "NOT_SUPPORTED" in typed or typed.count("Get().TrackEvent(") != 12:
    print("web analytics events do not use the page's analytics")
    sys.exit(1)
if '{\\"analytics\\":true}' not in web_cpp or '{\\"analytics\\":false}' not in web_cpp:
    print("web consent does not use the page's key")
    sys.exit(1)
launch = web_cpp.split("FBlaziumWebBackend::RecordEvent(", 1)[1].split("FBlaziumWebBackend::Dispatch(", 1)[0]
for key in ("event", "fields", "launch_batch", "partial", "request_id", "build_id", "events", "event_id", "session_id", "client_time"):
    if 'TEXT("' + key + '")' not in launch:
        print("web event message is missing " + key)
        sys.exit(1)
js = Path("Web/blazium_bridge.js").read_text(encoding="utf-8")
if "window.Blazium" not in js or "godotCall" not in js or "/blazium/token" not in js or "BlaziumWeb_ErrorsRefused" not in js:
    print("web bridge does not call the host")
    sys.exit(1)
for banned in (
    "https://api.blazium.online",
    "https://sapi.blazium.online",
    "https://login.blazium.online",
    "wss://lobby.blazium.online",
    "https://stun.blazium.online",
):
    if banned in js:
        print("web bridge names a direct origin")
        sys.exit(1)
plugin = Path("BlaziumGames.uplugin").read_text(encoding="utf-8")
for name in ("Win64", "Linux", "LinuxArm64", "Mac", "Android", "IOS", "HTML5", "WebGPU", "Wasm"):
    if '"' + name + '"' not in plugin:
        print("platform allow list missing " + name)
        sys.exit(1)
if "BLAZIUM_WEB=1" not in build or '"HTML5"' not in build or '"WebGPU"' not in build:
    print("web builds do not define BLAZIUM_WEB")
    sys.exit(1)
if 'PlatformName == "Wasm"' not in build or 'PublicSystemLibraries.Add("--js-library=" + Bridge)' not in build:
    sys.exit("Wasm must pass the bridge as an Emscripten JS library")
if "PublicAdditionalLibraries.Add(Bridge)" not in build or "RuntimeDependencies.Add(" not in build:
    sys.exit("keep the existing HTML5 and WebGPU build inputs")
if "blazium_bridge.js" not in build:
    print("web bridge is not staged")
    sys.exit(1)
if "BLAZIUM_WEB" not in player_cpp or 'TEXT("GetToken")' not in player_cpp or "IsClientSession" not in player_cpp:
    print("GetToken does not use the web token endpoint when there is no DLL session")
    sys.exit(1)
if "BLAZIUM_WEB" not in sapi_cpp or "CallMapped" not in sapi_cpp or 'TEXT("CallLogic")' not in sapi_cpp:
    print("CallLogic does not use the web host")
    sys.exit(1)
# The owner allowed these words: the checkboxes name the version of the operating system, because it is sent.
form = Path("Source/BlaziumGames/Private/BlaziumBugForm.cpp").read_text(encoding="utf-8")
if form.count("engine, operating system and its version, window size, language, last log lines") != 2:
    print("the bug report form does not name the operating system and its version")
    sys.exit(1)
# Text 2 is shared with the approved usage prompt in the engine and Defold.
usage = (
    "Send play sessions, launch health, and gameplay events with a random ID for this installation. "
    "Crash reports you send get the same ID, so a crash can be matched to its play session. "
    "If you are signed in, the game can also count your launch for its store page."
)
if f'return TEXT("{usage}");' not in bp_cpp:
    sys.exit("the Blueprint usage prompt must return the approved text 2")
for node in ("GetPlaySessionConsentText", "SetPlaySessionConsent"):
    if not re.search(rf"UFUNCTION\(Blueprint(?:Pure|Callable),[^\n]*\)\s*static FString {node}\(", bp):
        sys.exit(f"missing Blueprint consent node {node}")
sender_header = Path("Source/BlaziumGames/Private/BlaziumEventSender.h").read_text(encoding="utf-8")
if "PlaySessionText = 2;" not in sender_header:
    sys.exit("the approved play session text is version 2")
if not re.search(r"UFUNCTION\(BlueprintCallable,[^\n]*\)\s*static void SetPlaySessionScene\(", bp):
    sys.exit("missing Blueprint scene node")
choice = bp_cpp.split("UBlaziumBlueprintLibrary::SetPlaySessionConsent(", 1)[1].split("\n}", 1)[0]
web = choice.split("#if BLAZIUM_WEB", 1)[1].split("#else", 1)[0]
if not ("DisplayedText.Equals(GetPlaySessionConsentText(), ESearchCase::CaseSensitive)" in choice.split("#if BLAZIUM_WEB")[0]
        and "SetUsageFromWindowV2(bAllow, FString())" in web and "NOT_SUPPORTED" not in web):
    sys.exit("browser consent must forward the exact versioned choice, including a refusal")
if "FBlaziumApi::Get().SetPlaySessionScene(Scene);" not in bp_cpp or "FBlaziumWebSessions::SetPlayScene(Scene);" not in api:
    sys.exit("the scene node must reach the browser adapter")
# Validate arguments as well as route names. Missing ready defaults to true on the web.
for method, field, value in (("SendChat", "message", "Text"), ("Kick", "peer_id", "PeerId")):
    body = api.split("FBlaziumApi::" + method + "(", 1)[1].split("\n}", 1)[0]
    if f'\\"{field}\\"' not in body or f"EscapeJson({value})" not in body:
        sys.exit(f"{method} must send the escaped {field} value")
ready = api.split("FBlaziumApi::SetReady(", 1)[1].split("\n}", 1)[0]
if not all(value in ready for value in ("bReady ?", r'\"ready\":true', r'\"ready\":false')):
    sys.exit("SetReady must preserve both boolean values")
# The lobby server refuses a type that is not the one set for the game, so an example passes an empty text.
if re.search(r'CreateLobby\(TEXT\("[^"]', Path("README.md").read_text(encoding="utf-8")):
    sys.exit("README.md creates a lobby with a type of its own")
print("unreal contract ok")
