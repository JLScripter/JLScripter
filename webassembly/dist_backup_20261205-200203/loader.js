"use strict";

customElements.define("jls-app", class extends HTMLElement {});

async function initialize() {
    const output = document.getElementById("output");
    const run = document.getElementById("run");

    try {
        const response = await fetch("example.wasm");
        if (!response.ok) {
            throw new Error(`HTTP ${response.status}`);
        }
        const { instance } = await WebAssembly.instantiate(
            await response.arrayBuffer(),
            { env: { emit(value) { output.textContent += `${value}\n`; } } }
        );
        run.onclick = () => {
            output.textContent = "";
            try {
                instance.exports.jls_run();
            } catch (error) {
                output.textContent += `WasmError: ${error.message}`;
            }
        };
        run.disabled = false;
        output.textContent = "Runtime pronto";
    } catch (error) {
        output.textContent = `WasmError: ${error.message}`;
    }
}

initialize();
