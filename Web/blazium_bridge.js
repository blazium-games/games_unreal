// In-page bridge for HTML5 and WebGPU builds.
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

var BLAZIUM_NO_HOST = "{\"ok\":false,\"code\":\"NO_HOST\",\"error\":{\"code\":\"NO_HOST\",\"message\":\"window.Blazium is not available\",\"retryable\":false}}";
var BLAZIUM_TIMEOUT = "{\"ok\":false,\"code\":\"TIMEOUT\",\"error\":{\"code\":\"TIMEOUT\",\"message\":\"the host did not answer\",\"retryable\":true}}";

function blaziumFinish(requestId, text) {
    var ptr = blaziumAlloc(text || BLAZIUM_NO_HOST);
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
            blaziumFinish(requestId, BLAZIUM_NO_HOST);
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
                blaziumFinish(requestId, text || BLAZIUM_TIMEOUT);
            });
        } catch (err) {
            blaziumFinish(requestId, "{\"ok\":false,\"code\":\"SERVER_ERROR\",\"error\":{\"code\":\"SERVER_ERROR\",\"message\":\"the host call failed\",\"retryable\":false}}");
        }
    },

    // POST {audience} to the token URL. The URL must be https and must name /blazium/token.
    BlaziumWeb_PostToken: function (urlPtr, audiencePtr) {
        var url = UTF8ToString(urlPtr);
        var audience = UTF8ToString(audiencePtr);
        var text = BLAZIUM_NO_HOST;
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

if (typeof mergeInto === "function" && typeof LibraryManager !== "undefined") {
    mergeInto(LibraryManager.library, LibraryBlaziumBridge);
}
