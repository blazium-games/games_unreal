// Test the browser bridge with an asynchronous lobby refusal.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const calls = [];
let observer, subscriptions = 0, removed = 0;
const host = {
    godotCall(method, params, answer) { answer({ok:true}); },
    godotOnEvent() { throw Error("must not replace the page listener"); },
    onLobbyChatRejected(fn) {
        observer = fn;
        subscriptions++;
        return () => { removed++; observer = null; };
    }
};
const env = {
    Module: {}, window: {Blazium: host}, UTF8ToString: s => s,
    lengthBytesUTF8: s => Buffer.byteLength(s), _malloc: () => ({}),
    stringToUTF8: (s, ptr) => { ptr.value = s; }, _free() {},
    _BlaziumWeb_Complete: (id, ptr) => calls.push([id, JSON.parse(ptr.value)])
};
vm.runInNewContext(fs.readFileSync("Web/blazium_bridge.js", "utf8"), env);
const bridge = env.LibraryBlaziumBridge;
const send = id => bridge.BlaziumWeb_GodotCallAsync("lobby.chat", "{}", id);
send(1);
send(2);
assert.equal(subscriptions, 1);
assert.deepEqual(calls, [[1, {ok:true}], [2, {ok:true}]]);
assert.equal(bridge.BlaziumWeb_PopChatRejection(), 0);
const msg = {request_id:"1",code:"CHAT_REJECTED",message:"No chat"};
observer(msg);
assert.deepEqual(JSON.parse(bridge.BlaziumWeb_PopChatRejection().value), msg);
assert.equal(bridge.BlaziumWeb_PopChatRejection(), 0);
observer(msg);
bridge.BlaziumWeb_ResetChatRejections();
assert.equal(removed, 1);
assert.equal(bridge.BlaziumWeb_PopChatRejection(), 0);
delete host.onLobbyChatRejected;
send(3);
assert.equal(calls[2][1].ok, true);
console.log("Unreal chat bridge passed");
