// Offline ABI probe. WebAssembly validates the real i32/i64 import boundaries.
// The small linker below models Emscripten signatures, dependencies and proxies.
// This does not replace packaging and running an Unreal game with emsdk.
const api1570 = {
    HasHost: "i", ErrorsRefused: "ii", Origin: "p", HostName: "p", Free: "vp",
    GodotCallAsync: "vppi", PostToken: "ppp", PopChatRejection: "p", ResetChatRejections: "v"
};

function check1570(value, label) {
    if (!value) throw Error(label);
}

function module1570(large) {
    const number = x => x < 128 ? [x] : [(x & 127) | 128, ...number(x >>> 7)];
    const string = s => [...number(s.length), ...new TextEncoder().encode(s)];
    const section = (index, entries) => {
        const bytes = [...number(entries.length), ...entries.flat()];
        return [index, ...number(bytes.length), ...bytes];
    };
    const types = { i: 0x7f, p: large ? 0x7e : 0x7f };
    const keys = Object.keys(api1570);
    return new WebAssembly.Module(Uint8Array.from([
        0, 97, 115, 109, 1, 0, 0, 0,
        ...section(1, keys.map(key => {
            const [out, ...args] = api1570[key];
            return [0x60, args.length, ...args.map(c => types[c]), ...(out === 'v' ? [0] : [1, types[out]])];
        })),
        ...section(2, keys.map((key, i) => [...string('env'), ...string(key), 0, i])),
        ...section(7, keys.map((key, i) => [...string(key), 0, i]))
    ]));
}

function link1570(source, large, env, proxy) {
    let lib;
    Function("MEMORY64", "addToLibrary", source)(large ? 2 : 0, value => { lib = value; });
    check1570(lib, "JS library missing");
    const built = { ...env };
    function resolve(name) {
        if (Object.hasOwn(built, name)) return built[name];
        const body = lib[name];
        check1570(body, "undeclared dependency " + name);
        if (typeof body !== "function") return structuredClone(body);
        const sig = lib[name + "__sig"];
        const main = lib[name + "__proxy"] === "sync";
        if (main && proxy) {
            check1570(sig[0] !== 'p', "pointer returned directly through a sync proxy");
            return built[name] = (...args) => proxy(name, args);
        }
        const params = { Module: env.Module, window: env.window, XMLHttpRequest: env.XMLHttpRequest };
        for (const dep of lib[name + "__deps"] || []) {
            params[dep.startsWith("$") ? dep.slice(1) : "_" + dep] = resolve(dep);
        }
        // Reconstruct each symbol without access to the input file's lexical scope.
        const fn = Function(...Object.keys(params), "return (" + body.toString() + ")")(...Object.values(params));
        if (!sig) return built[name] = fn;
        return built[name] = (...args) => {
            const ret = fn(...args.map((v,i) => sig[i+1] === "p" ? Number(v) : v));
            return sig[0] === 'p' && large ? BigInt(ret) : ret;
        };
    }
    const imports = {};
    for (const [key, sig] of Object.entries(api1570)) {
        const symbol = 'BlaziumWeb_' + key;
        check1570(lib[symbol + '__sig'] === sig, "signature " + key);
        imports[key] = resolve(symbol);
    }
    return { api: new WebAssembly.Instance(module1570(large), {env:imports}).exports,
        dispatch(name, args) {
            check1570(lib[name + '__proxy'] === "sync", "unexpected page call");
            return resolve(name)(...args);
        } };
}

// Place 64-bit test addresses above 4 GiB without allocating a huge heap.
function heap1570(large, memory) {
    const base = large ? 2 ** 32 : 0;
    const bytes = new Uint8Array(memory.buffer);
    let next = 32;
    function start(ptr) {
        check1570(Number.isSafeInteger(ptr) && ptr > base && ptr < base + bytes.length, 'pointer narrowed');
        return ptr - base;
    }
    function malloc(size) {
        const p = base + next;
        next += size;
        check1570(next < bytes.length, 'heap full');
        return p;
    }
    const encode = s => new TextEncoder().encode(s);
    function put(s, p, size) {
        const raw = encode(s);
        check1570(raw.length < size, 'truncated string');
        bytes.set(raw, start(p));
        bytes[start(p)+raw.length] = 0;
    }
    const read = p => new TextDecoder('utf-8', { fatal: true }).decode(bytes.slice(start(p), bytes.indexOf(0, start(p))));
    return { malloc, free: start, $lengthBytesUTF8: s => encode(s).length, $stringToUTF8: put, $UTF8ToString: read,
        string(s) {
            const size = encode(s).length + 1, p = malloc(size);
            put(s,p,size);
            return large ? BigInt(p) : p;
        },
        read: p => read(Number(p)) };
}

function host1570(large, memory, window) {
    const heap = heap1570(large, memory);
    const calls = [], replies = [];
    let reject, removed = 0;
    const endpoint = {
        godotCall(method, params, reply) {
            calls.push({ method, data: JSON.parse(params) });
            queueMicrotask(() => reply({ ok:true, method }));
        },
        godotOnEvent() { throw Error("replaced listener"); },
        onLobbyChatRejected(fn) {
            reject = fn;
            return () => { reject = null; removed++; };
        }
    };
    const env = { ...heap, Module:{}, window, XMLHttpRequest:class { constructor() { throw Error("no network"); } },
        BlaziumWeb_Complete(id,ptr) {
            check1570(typeof ptr === (large ? 'bigint' : 'number'), 'callback pointer width');
            replies.push([id, JSON.parse(heap.read(ptr))]);
        }};
    return {env, calls, replies, endpoint, rejectOnce() {
        reject({ code:'CHAT_REJECTED', message:'No chat' });
    }, removed: () => removed };
}

async function test1570(source, large) {
    const memory = new WebAssembly.Memory({initial:1});
    const store = new Map();
    const window = {location:{origin:"https://host.invalid",hostname:"host.invalid",pathname:"/game/index.html"},
        localStorage:{ getItem:k=>store.get(k), setItem:(k,v)=>store.set(k,v), removeItem:k=>store.delete(k) }};
    const mock = host1570(large, memory, window);
    const page = link1570(source, large, mock.env);
    const worker = link1570(source, large, {Module:{},free:mock.env.free}, page.dispatch);
    const { api } = worker;
    const ptr = mock.env.string;
    const zero = large ? 0n : 0;
    check1570(api.HasHost()===0,"absent host");
    api.GodotCallAsync(ptr("player.event"),ptr("{}"),1);
    check1570(mock.replies[0][1].code==="NO_HOST","missing host reply");
    window.Blazium=mock.endpoint;
    check1570(api.HasHost()===1,"host present");
    for (const [address, expected] of [[api.Origin(),window.location.origin],[api.HostName(),window.location.hostname]]) {
        check1570(mock.env.read(address)===expected,'page origin');
        api.Free(address);
    }
    check1570(api.ErrorsRefused(1)===1 && api.ErrorsRefused(-1)===1 && api.ErrorsRefused(0)===0,"local preference");
    const unavailable=api.PostToken(ptr(""),ptr("test"));
    check1570(JSON.parse(mock.env.read(unavailable)).code==="NO_HOST","absent endpoint");
    api.Free(unavailable);
    api.GodotCallAsync(ptr("player.event"),ptr('{"event":"start"}'),2);
    api.GodotCallAsync(ptr("lobby.chat"),ptr('{"message":"Café 🌱"}'),3);
    await Promise.resolve();
    check1570(mock.calls[0].method==='player.event' && mock.calls[0].data.event==='start' && mock.calls[1].data.message==='Café 🌱','UTF-8 host call');
    check1570(mock.replies.length===3 && mock.replies[2][0]===3 && mock.replies[2][1].method==='lobby.chat','callback');
    check1570(api.PopChatRejection()===zero,'empty queue');
    mock.rejectOnce();
    const notice=api.PopChatRejection();
    check1570(JSON.parse(mock.env.read(notice)).code==='CHAT_REJECTED','chat refusal');
    api.Free(notice);
    check1570(api.PopChatRejection()===zero,'consume once');
    for(let i=0;i<65;i++)mock.rejectOnce();
    for(let i=0;i<64;i++){
        const result=api.PopChatRejection();
        check1570(result!==zero,'bounded queue');
        api.Free(result);
    }
    check1570(api.PopChatRejection()===zero,'capacity');
    api.ResetChatRejections();
    check1570(mock.removed()===1,'reset');
    console.log("Typed WebAssembly bridge OK, "+(large?"i64":"i32"));
}
if(typeof require==='function' && require.main===module){
    const source = require('node:fs').readFileSync('Web/blazium_bridge.js','utf8');
    (async()=>{await test1570(source,false);await test1570(source,true)})().catch(e=>{console.error(e);process.exitCode=1;});
}
