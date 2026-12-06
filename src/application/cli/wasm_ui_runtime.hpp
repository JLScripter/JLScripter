#pragma once
namespace JlsWasmUI {
inline constexpr const char* html = R"HTML(<!doctype html>
<html lang="pt-BR">
    <head>
        <meta charset="utf-8">
        <meta name="viewport" content="width=device-width, initial-scale=1">
        <meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'self' 'wasm-unsafe-eval'; style-src 'self'; img-src 'self' data:; connect-src 'self' https:; worker-src 'self'; manifest-src 'self'; base-uri 'none'; form-action 'none'">
        <link rel="stylesheet" href="assets/style.css">
        <title>JLScript App</title>
    </head>
    <body>
        <jls-app id="jls-root"></jls-app>
        <pre id="jls-output" aria-live="polite" hidden></pre>
        <script src="loader.js" defer></script>
    </body>
</html>
)HTML";
inline constexpr const char* loader = R"JS("use strict";

async function initialize() {
    const root = document.getElementById("jls-root");
    const output = document.getElementById("jls-output");
    const values = new Map([[0, null]]), live = new Set([0]);
    const bindings = new Map(), routes = new Map();
    const decoder = new TextDecoder("utf-8", {fatal: true});
    const prefix = "jls:" + new URL(".", location.href).pathname + ":";
    let instance, next = 1, budget = 0, running = false, nodes = 0, requests = 0;
    function value(id) {
        if (!values.has(id)) throw new Error("Invalid WASM handle");
        return values.get(id);
    }
    function put(v) {
        if (values.size >= 100000 || next >= 2147483647) throw new Error("Value limit");
        if (typeof v === "number" && !Number.isFinite(v)) throw new Error("Non-finite number");
        if (typeof v === "string" && v.length > 1048576) throw new Error("String limit");
        const id = next++; values.set(id, v); return id;
    }
    function text(v) { return v === null ? "null" : typeof v === "object" ? JSON.stringify(v) : String(v); }
    function number(v) { if (typeof v !== "number" || !Number.isFinite(v)) throw new Error("Expected number"); return v; }
    function convert(v) { if (typeof v !== "number" && (typeof v !== "string" || !v.trim())) throw new Error("Expected numeric value"); return number(Number(v)); }
    function display(message) { output.hidden = false; output.textContent = (output.textContent + message + "\n").slice(-65536); }
    function element(id) { const v = value(id); if (!(v instanceof HTMLElement) || !root.contains(v)) throw new Error("Invalid DOM node"); return v; }
    function byId(id) { const node = document.getElementById(text(value(id))); if (!node || node === root || !root.contains(node)) throw new Error("Element not found: " + text(value(id))); return node; }
    function key(k) { if (!["string", "number"].includes(typeof k) || ["__proto__", "prototype", "constructor"].includes(String(k))) throw new Error("Invalid member"); return k; }
    function setRoute() {
        if (!routes.size) return;
        const path = location.hash.slice(1) || "/";
        for (const [name, id] of routes) { const node = document.getElementById(id); if (node && root.contains(node)) node.hidden = path !== name; }
    }
    function invoke(action) {
        if (running) throw new Error("Reentrant WASM call");
        running = true; budget = 0;
        try {
            action();
            for (const [node, id] of bindings) {
                if (!root.contains(node)) bindings.delete(node);
                else { const nextText = text(value(instance.exports.jls_binding(id))); if (node.textContent !== nextText) node.textContent = nextText; }
            }
            setRoute();
        } catch (error) { display("JLScript: " + error.message); console.error(error); }
        finally {
            try {
                live.clear(); live.add(0); instance.exports.jls_roots();
                for (const id of values.keys()) if (!live.has(id)) values.delete(id);
            } finally { running = false; }
        }
    }
    function event(id, arg) { invoke(() => instance.exports.jls_event(id, put(arg))); }
    const env = {
        hs(ptr, len) {
            if (len < 0 || len > 1048576 || ptr < 0 || ptr + len > instance.exports.memory.buffer.byteLength) throw new Error("Invalid string memory");
            return put(decoder.decode(new Uint8Array(instance.exports.memory.buffer, ptr, len)));
        },
        hn: put, hb: v => put(Boolean(v)), num: id => number(value(id)), truth: id => !Array.isArray(value(id)) && Boolean(value(id)),
        bin(op, a, b) {
            const x = value(a), y = value(b);
            switch (op) {
            case 0: return put(typeof x === "string" || typeof y === "string" ? text(x) + text(y) : number(x) + number(y));
            case 1: return put(number(x) - number(y));
            case 2: return put(number(x) * number(y));
            case 3: if (number(y) === 0) throw new Error("Division by zero"); return put(number(x) / y);
            case 4: if (number(y) === 0) throw new Error("Division by zero"); return put(number(x) % y);
            case 5: return put(x === y);
            case 6: return put(x !== y);
            case 7: return put(number(x) < number(y));
            case 8: return put(number(x) <= number(y));
            case 9: return put(number(x) > number(y));
            case 10: return put(number(x) >= number(y));
            default: throw new Error("Invalid operator");
            }
        },
        ha: () => put([]), ho: () => put(Object.create(null)),
        hap: (a, b) => value(a).push(value(b)),
        hset: (a,b,c) => { value(a)[key(value(b))] = value(c); },
        hassign(a,b,c,member) {
            const o=value(a), k=key(value(b)), v=value(c);
            if (!o || typeof o!=="object" || o instanceof HTMLElement) throw new Error("Invalid assignment target");
            if (Array.isArray(o)) {
                if (member || !Number.isInteger(k) || k<0 || k>=o.length) throw new Error("Invalid array index");
            } else if (typeof k!=="string") throw new Error("Object key must be text");
            const seen=new Set(), pending=[v];
            while(pending.length) {
                const item=pending.pop();
                if(item===o) throw new Error("Cyclic assignment");
                if(item && typeof item==="object" && !seen.has(item)) {
                    seen.add(item); if(seen.size>100000) throw new Error("Collection limit");
                    for(const child of Object.values(item)) pending.push(child);
                }
            }
            o[k]=v; return c;
        },
        hget: (a,b) => { const o = value(a), k = key(value(b)); if (!o || typeof o !== "object") throw new Error("Invalid member access"); return put(Object.hasOwn(o,k) ? o[k] : null); },
        hstr: a => put(text(value(a))), hint: a => put(Math.trunc(convert(value(a)))), hfloat: a => put(convert(value(a))),
        show: a => { display(text(value(a))); return 0; },
        json_parse: a => put(JSON.parse(text(value(a)))), json_string: a => put(JSON.stringify(value(a))),
        keep: a => live.add(a), tick: () => { if (++budget > 512) throw new Error("Function budget exceeded"); },
        dom_clear() { root.replaceChildren(); bindings.clear(); routes.clear(); nodes = 0; },
        dom_node(parent, tag) {
            if (++nodes > 10000) throw new Error("DOM limit");
            const node = document.createElement(text(value(tag)));
            (parent === 0 ? root : element(parent)).append(node); return put(node);
        },
        dom_attr(id, k, val) {
            const node = element(id); let name = text(value(k)); const v = value(val);
            const names = {ariaLabel: "aria-label", ariaDescription: "aria-description", readOnly: "readonly", tabIndex: "tabindex"};
            name = names[name] || name;
            if (name === "id" && (typeof v !== "string" || !v || document.getElementById(v))) throw new Error("Duplicate or invalid id");
            if (name === "src" && (typeof v !== "string" || !v.startsWith("data:image/svg+xml;base64,"))) throw new Error("Only generated icon sources allowed");
            if (["disabled", "hidden", "checked", "selected", "required", "multiple", "readonly"].includes(name)) {
                if (typeof v !== "boolean") throw new Error("Expected boolean attribute"); node.toggleAttribute(name, v);
            } else node.setAttribute(name, text(v));
        },
        dom_set_attr(id,k,v) {
            const node=byId(id), name=text(value(k));
            const allowed=new Set(["class","title","placeholder","disabled","hidden","checked","selected","required","multiple","readOnly","tabIndex","ariaLabel","ariaDescription","role","alt","width","height","min","max","step"]);
            if(!allowed.has(name)) throw new Error("Unsupported dynamic attribute: "+name);
            env.dom_attr(put(node),k,v); return 0;
        },
        dom_content: (id, v) => { element(id).textContent = text(value(v)); },
        dom_bind: (id, binding) => bindings.set(element(id), binding),
        dom_event(id, type, callback) {
            element(id).addEventListener(text(value(type)), e => {
                if (e.type === "submit") e.preventDefault();
                event(callback, e.target.type === "checkbox" ? e.target.checked : ("value" in e.target ? e.target.value : null));
            });
        },
        dom_text: (id, v) => { const n = byId(id); if (n.children.length) throw new Error("Text target has child elements"); bindings.delete(n); n.textContent = text(value(v)); return 0; },
        dom_value: id => { const n = byId(id); if (!("value" in n)) throw new Error("Not an input"); return put(n.type === "checkbox" ? n.checked : n.value); },
        dom_set_value: (id,v) => { const n = byId(id); if (!("value" in n)) throw new Error("Not an input"); if (n.type === "checkbox") n.checked = Boolean(value(v)); else n.value = text(value(v)); return 0; },
        dom_title: id => { document.title = text(value(id)); return 0; },
        store: (k,v) => { const data = JSON.stringify(value(v)); if (data.length > 1048576) throw new Error("Storage limit"); localStorage.setItem(prefix + text(value(k)), data); return 0; },
        load: k => put(JSON.parse(localStorage.getItem(prefix + text(value(k))) || "null")),
        remove_store: k => { localStorage.removeItem(prefix + text(value(k))); return 0; },
        route: (p,id) => { const path = text(value(p)); if (!/^\/[a-zA-Z0-9/_-]*$/.test(path)) throw new Error("Invalid route"); routes.set(path, byId(id).id); return 0; },
        navigate: p => { const path = text(value(p)); if (!routes.has(path)) throw new Error("Unknown route"); location.hash = path; return 0; },
        web_fetch(url, success, failure) { return env.web_request(url, 0, success, failure); },
        web_request(url, options, success, failure) {
            const config = value(options) ?? {};
            if (typeof config !== "object" || Array.isArray(config)) throw new Error("Invalid request options");
            const method = String(config.method ?? "GET").toUpperCase();
            if (!["GET", "POST", "PUT", "PATCH", "DELETE", "HEAD"].includes(method)) throw new Error("Invalid HTTP method");
            const timeoutMs = config.timeout ?? 15000;
            if (!Number.isInteger(timeoutMs) || timeoutMs < 100 || timeoutMs > 60000) throw new Error("Invalid timeout");
            const headers = new Headers(config.headers ?? {});
            let body;
            if (Object.hasOwn(config, "body")) {
                if (method === "GET" || method === "HEAD") throw new Error("Body not allowed");
                body = JSON.stringify(config.body);
                if (new TextEncoder().encode(body).length > 1048576) throw new Error("Request body limit");
                if (!headers.has("Content-Type")) headers.set("Content-Type", "application/json");
            }
            const target = new URL(text(value(url)), location.href);
            if (target.username || target.password || !(target.protocol === "https:" || (target.protocol === "http:" && target.origin === location.origin))) throw new Error("HTTPS or local same-origin required");
            if (requests >= 8) throw new Error("Request limit"); ++requests;
            (async () => {
                const controller = new AbortController(), timeout = setTimeout(() => controller.abort(), timeoutMs);
                try {
                    const response = await fetch(target, {method, headers, body, credentials: "omit", redirect: "error", signal: controller.signal});
                    if (!response.ok) throw new Error("HTTP " + response.status);
                    if (!response.body || response.status === 204 || method === "HEAD") { event(success, null); return; }
                    const reader = response.body.getReader(); let size = 0; const chunks = [];
                    for (;;) { const {done,value} = await reader.read(); if (done) break; size += value.length; if (size > 1048576) { await reader.cancel(); throw new Error("Response limit"); } chunks.push(value); }
                    const bytes = new Uint8Array(size); let offset = 0; for (const chunk of chunks) { bytes.set(chunk,offset); offset += chunk.length; }
                    const result = decoder.decode(bytes);
                    event(success, result.length ? JSON.parse(result) : null);
                } catch (error) { event(failure,error.message); }
                finally { clearTimeout(timeout); --requests; }
            })(); return 0;
        }
    };
    try {
        const response = await fetch("example.wasm"); if (!response.ok) throw new Error("HTTP " + response.status);
        ({instance} = await WebAssembly.instantiate(await response.arrayBuffer(), {env}));
        window.addEventListener("hashchange", setRoute); invoke(() => instance.exports.jls_run());
    } catch (error) { display("WASM: " + error.message); }
}

initialize();
)JS";
}
