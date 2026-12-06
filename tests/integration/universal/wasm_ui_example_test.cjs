// Runs the generated WASM and browser bridge for the minimal documented UI sample.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
const dist = process.argv[2];
if (!dist) throw new Error('usage: node wasm_ui_example_test.cjs dist');
class Element {
	constructor(tag) {
		this.tagName = tag;
		this.children = [];
		this.attributes = {};
		this.handlers = {};
		this.textContent = '';
		this.hidden = false;
	}
	append(node) {
		this.children.push(node);
	}
	contains(node) {
		return node === this || this.children.some(child => child.contains(node));
	}
	replaceChildren() {
		this.children = [];
	}
	setAttribute(name, value) {
		this.attributes[name] = value;
		if (name === 'id' || name === 'type' || name === 'value') this[name] = value;
	}
	toggleAttribute(name, value) {
		this[name] = value;
	}
	addEventListener(name, callback) {
		this.handlers[name] = callback;
	}
	click() {
		this.handlers.click({
			type: 'click',
			target: this,
			preventDefault() {}
		});
	}
}
(async () => {
	const root = new Element('jls-app');
	root.id = 'jls-root';
	const output = new Element('pre');
	output.id = 'jls-output';

	function find(node, id) {
		if (node.id === id) return node;
		for (const child of node.children) {
			const match = find(child, id);
			if (match) return match;
		}
		return null;
	}
	const document = {
		getElementById: id => find(root, id) || (output.id === id ? output : null),
		createElement: tag => new Element(tag)
	};
	const errors = [];
	const globals = {
		document,
		location: {
			href: 'http://localhost:8080/',
			origin: 'http://localhost:8080',
			hash: ''
		},
		HTMLElement: Element,
		TextDecoder,
		URL,
		WebAssembly,
		Uint8Array,
		AbortController,
		setTimeout,
		clearTimeout,
		window: {
			addEventListener() {}
		},
		localStorage: {
			setItem() {},
			getItem() {
				return null;
			}
		},
		console: {
			error: error => errors.push(String(error))
		},
		fetch: async url => {
			const file = new URL(url, 'http://localhost:8080/').pathname.slice(1);
			return new Response(fs.readFileSync(path.join(dist, file)));
		}
	};
	vm.runInNewContext(fs.readFileSync(path.join(dist, 'loader.js'), 'utf8'), globals);
	await new Promise(resolve => setTimeout(resolve, 30));
	const byId = id => document.getElementById(id);
	assert.equal(root.children[0].tagName, 'main', output.textContent);
	assert.equal(byId('resultado').textContent, 'Aguardando...');
	byId('Testar');
	const button = root.children[0].children[2];
	assert.equal(button.tagName, 'button');
	assert.equal(button.textContent, 'Testar');
	button.click();
	assert.equal(byId('resultado').textContent, 'WASM funcionando!');
	assert.deepEqual(errors, []);
	console.log('PASS: actual WASM UI sample renders and button callback updates text');
})().catch(error => {
	console.error(error);
	process.exitCode = 1;
});
