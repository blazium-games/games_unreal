// In-page bridge for HTML5, WebGPU and Wasm builds.
// godotCall talks to window.Blazium. Scoped credentials are a POST of /blazium/token.
// The native side chooses the token URL (Discord proxy, or the https origin plus this path).

function blaziumAlloc(text) {
    var value = text || "";
    var size = lengthBytesUTF8(value) + 1;
    var ptr = _malloc(size);
    stringToUTF8(value, ptr, size);
    return ptr;
}

function blaziumHost() {
    if (typeof window === "undefined" || !window.Blazium || typeof window.Blazium.godotCall !== "function") {
        return null;
    }
    return window.Blazium;
}

var blaziumErrors = {
    noHost: "{\"ok\":false,\"code\":\"NO_HOST\",\"error\":{\"code\":\"NO_HOST\",\"message\":\"window.Blazium is not available\",\"retryable\":false}}",
    timeout: "{\"ok\":false,\"code\":\"TIMEOUT\",\"error\":{\"code\":\"TIMEOUT\",\"message\":\"the host did not answer\",\"retryable\":true}}"
};

function blaziumFinish(requestId, text) {
    var ptr = blaziumAlloc(text || blaziumErrors.noHost);
    if (typeof _BlaziumWeb_Complete === "function") {
        _BlaziumWeb_Complete(requestId, ptr);
    }
    _free(ptr);
}

var LibraryBlaziumBridge = {
    BlaziumWeb_PopChatRejection: function () {
        var state = Module.blaziumChat;
        return state && state.queue.length ? blaziumAlloc(state.queue.shift()) : 0;
    },

    BlaziumWeb_ResetChatRejections: function () {
        var state = Module.blaziumChat;
        Module.blaziumChat = null;
        if (state && state.off) state.off();
    },

    BlaziumWeb_HasHost: function () {
        return blaziumHost() ? 1 : 0;
    },

    // Keeps a no to error events, because the page keeps only the choice for usage. 1 saves it, 0 removes it
    // and -1 reads it. Each game on the platform has its own address. Elsewhere the folder tells them apart.
    // Without storage the answer is the value itself, and the no counts until the page is reloaded.
    BlaziumWeb_ErrorsRefused: function (value) {
        try {
            var own = /^[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}\./i.test(window.location.hostname);
            var key = "blazium_errors_refused" + (own ? "" : ":" + window.location.pathname.replace(/[^\/]*$/, ""));
            if (value === 1) {
                window.localStorage.setItem(key, "1");
            } else if (value === 0) {
                window.localStorage.removeItem(key);
            }
            return window.localStorage.getItem(key) === "1" ? 1 : 0;
        } catch (err) {
            return value === 1 ? 1 : 0;
        }
    },

    BlaziumWeb_Origin: function () {
        var origin = "";
        try {
            origin = (typeof window !== "undefined" && window.location && window.location.origin) ? String(window.location.origin) : "";
        } catch (err) {
            origin = "";
        }
        return blaziumAlloc(origin);
    },

    BlaziumWeb_HostName: function () {
        var host = "";
        try {
            host = (typeof window !== "undefined" && window.location && window.location.hostname) ? String(window.location.hostname) : "";
        } catch (err) {
            host = "";
        }
        return blaziumAlloc(host);
    },

    BlaziumWeb_Free: function (ptr) {
        if (ptr) {
            _free(ptr);
        }
    },

    // window.Blazium.godotCall answers on a later turn. The callback copies the JSON back into the game.
    BlaziumWeb_GodotCallAsync: function (methodPtr, paramsPtr, requestId) {
        var host = blaziumHost();
        if (!host) {
            blaziumFinish(requestId, blaziumErrors.noHost);
            return;
        }
        var method = UTF8ToString(methodPtr);
        var params = UTF8ToString(paramsPtr);
        try {
            // Leave the page's existing godotOnEvent callback in place.
            if (method === "lobby.chat" && typeof host.onLobbyChatRejected === "function") {
                var state = Module.blaziumChat;
                if (!state || state.host !== host) {
                    if (state && state.off) state.off();
                    state = Module.blaziumChat = { host: host, queue: [] };
                    state.off = host.onLobbyChatRejected(function (detail) {
                        if (state.queue.length >= 64) state.queue.shift();
                        state.queue.push(JSON.stringify(detail));
                    });
                }
            }
            host.godotCall(method, params, function (json) {
                var text = "";
                if (typeof json === "string") {
                    text = json;
                } else {
                    try {
                        text = JSON.stringify(json);
                    } catch (err) {
                        text = "{\"ok\":false,\"code\":\"SERVER_ERROR\",\"error\":{\"code\":\"SERVER_ERROR\",\"message\":\"bad host reply\",\"retryable\":false}}";
                    }
                }
                blaziumFinish(requestId, text || blaziumErrors.timeout);
            });
        } catch (err) {
            blaziumFinish(requestId, "{\"ok\":false,\"code\":\"SERVER_ERROR\",\"error\":{\"code\":\"SERVER_ERROR\",\"message\":\"the host call failed\",\"retryable\":false}}");
        }
    },

    // POST {audience} to the token URL. The URL must be https and must name /blazium/token.
    BlaziumWeb_PostToken: function (urlPtr, audiencePtr) {
        var url = UTF8ToString(urlPtr);
        var audience = UTF8ToString(audiencePtr);
        var text = blaziumErrors.noHost;
        if (url.indexOf("https://") === 0 && url.indexOf("/blazium/token") >= 0) {
            try {
                var xhr = new XMLHttpRequest();
                xhr.open("POST", url, false);
                xhr.setRequestHeader("Content-Type", "application/json");
                xhr.setRequestHeader("Accept", "application/json");
                xhr.withCredentials = true;
                xhr.send(JSON.stringify({audience: audience}));
                if (xhr.status >= 200 && xhr.status < 300) {
                    text = xhr.responseText || "{\"ok\":false,\"code\":\"SERVER_ERROR\",\"error\":{\"code\":\"SERVER_ERROR\",\"message\":\"empty token reply\",\"retryable\":false}}";
                } else if (xhr.status === 0) {
                    text = "{\"ok\":false,\"code\":\"NETWORK\",\"error\":{\"code\":\"NETWORK\",\"message\":\"the token request failed\",\"retryable\":true}}";
                } else {
                    var retry = xhr.status >= 500 ? "true" : "false";
                    text = "{\"ok\":false,\"code\":\"http_" + xhr.status + "\",\"error\":{\"code\":\"http_" + xhr.status + "\",\"message\":\"the token was refused\",\"retryable\":" + retry + "}}";
                }
            } catch (err) {
                text = "{\"ok\":false,\"code\":\"NETWORK\",\"error\":{\"code\":\"NETWORK\",\"message\":\"the token request failed\",\"retryable\":true}}";
            }
        }
        return blaziumAlloc(text);
    }
};

// Emscripten serializes library functions individually. Register each helper
// so the linked functions do not depend on this file's outer scope.
if (typeof addToLibrary === "function" && typeof MEMORY64 !== "undefined") {
    var lib = {
        $blaziumErrors: blaziumErrors,
        $blaziumHost: blaziumHost,
        $blaziumAlloc__deps: ["malloc", "$lengthBytesUTF8", "$stringToUTF8"],
        $blaziumAlloc: blaziumAlloc,
        $blaziumFinish__deps: ["$blaziumAlloc", "$blaziumErrors", "BlaziumWeb_Complete", "free"],
        // Emscripten wraps malloc/free. Our exported C++ callback takes the
        // raw pointer, which is an i64 even with MEMORY64=2 lowering.
        $blaziumFinish: MEMORY64 ? function (requestId, text) {
            var ptr = blaziumAlloc(text || blaziumErrors.noHost);
            try {
                _BlaziumWeb_Complete(requestId, BigInt(ptr));
            } finally {
                _free(ptr);
            }
        } : blaziumFinish,

        BlaziumWeb_HasHost__deps: ["$blaziumHost"],
        BlaziumWeb_HasHost__sig: "i",
        BlaziumWeb_HasHost__proxy: "sync",
        BlaziumWeb_HasHost: LibraryBlaziumBridge.BlaziumWeb_HasHost,
        BlaziumWeb_ErrorsRefused__sig: "ii",
        BlaziumWeb_ErrorsRefused__proxy: "sync",
        BlaziumWeb_ErrorsRefused: LibraryBlaziumBridge.BlaziumWeb_ErrorsRefused,
        BlaziumWeb_ResetChatRejections__sig: "v",
        BlaziumWeb_ResetChatRejections__proxy: "sync",
        BlaziumWeb_ResetChatRejections: LibraryBlaziumBridge.BlaziumWeb_ResetChatRejections,
        BlaziumWeb_GodotCallAsync__deps: ["$blaziumHost", "$blaziumFinish", "$blaziumErrors", "$UTF8ToString"],
        BlaziumWeb_GodotCallAsync__sig: "vppi",
        // Copy the caller's temporary strings before the C++ call returns.
        BlaziumWeb_GodotCallAsync__proxy: "sync",
        BlaziumWeb_GodotCallAsync: LibraryBlaziumBridge.BlaziumWeb_GodotCallAsync,
        BlaziumWeb_Free__deps: ["free"],
        BlaziumWeb_Free__sig: "vp",
        BlaziumWeb_Free: LibraryBlaziumBridge.BlaziumWeb_Free,

        // A synchronous proxy returns a double. Keep that boundary numeric
        // and let Emscripten's 'p' wrapper handle the native pointer ABI on
        // the calling worker. These are exact JS heap offsets, never int32.
        BlaziumPage_Origin__deps: ["$blaziumAlloc"],
        BlaziumPage_Origin__sig: "d",
        BlaziumPage_Origin__proxy: "sync",
        BlaziumPage_Origin: LibraryBlaziumBridge.BlaziumWeb_Origin,
        BlaziumWeb_Origin__deps: ["BlaziumPage_Origin"],
        BlaziumWeb_Origin__sig: "p",
        BlaziumWeb_Origin: function () { return _BlaziumPage_Origin(); },

        BlaziumPage_HostName__deps: ["$blaziumAlloc"],
        BlaziumPage_HostName__sig: "d",
        BlaziumPage_HostName__proxy: "sync",
        BlaziumPage_HostName: LibraryBlaziumBridge.BlaziumWeb_HostName,
        BlaziumWeb_HostName__deps: ["BlaziumPage_HostName"],
        BlaziumWeb_HostName__sig: "p",
        BlaziumWeb_HostName: function () { return _BlaziumPage_HostName(); },

        BlaziumPage_PostToken__deps: ["$blaziumAlloc", "$blaziumErrors", "$UTF8ToString"],
        BlaziumPage_PostToken__sig: "ddd",
        BlaziumPage_PostToken__proxy: "sync",
        BlaziumPage_PostToken: LibraryBlaziumBridge.BlaziumWeb_PostToken,
        BlaziumWeb_PostToken__deps: ["BlaziumPage_PostToken"],
        BlaziumWeb_PostToken__sig: "ppp",
        BlaziumWeb_PostToken: function (url, audience) { return _BlaziumPage_PostToken(url, audience); },

        BlaziumPage_PopChatRejection__deps: ["$blaziumAlloc"],
        BlaziumPage_PopChatRejection__sig: "d",
        BlaziumPage_PopChatRejection__proxy: "sync",
        BlaziumPage_PopChatRejection: LibraryBlaziumBridge.BlaziumWeb_PopChatRejection,
        BlaziumWeb_PopChatRejection__deps: ["BlaziumPage_PopChatRejection"],
        BlaziumWeb_PopChatRejection__sig: "p",
        BlaziumWeb_PopChatRejection: function () { return _BlaziumPage_PopChatRejection(); }
    };
    addToLibrary(lib);
} else if (typeof mergeInto === "function" && typeof LibraryManager !== "undefined") {
    mergeInto(LibraryManager.library, LibraryBlaziumBridge);
}
