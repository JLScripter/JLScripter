// Real, isolated VS Code Extension Host, native jls.exe, actual PTY + named pipe.
const assert = require("assert");
const fs = require("fs");
const path = require("path");
const vscode = require("vscode");
const written = (root, name, value) => {
  const file = path.join(root, name);
  return fs.existsSync(file) && fs.readFileSync(file, "utf8") === value;
};
const delay = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
async function until(check, label, timeout = 15000) {
	const end = Date.now() + timeout;
	while (Date.now() < end) {
		if (check()) return;
		await delay(30);
	}
	throw new Error(`Timeout: ${label}`);
}
async function withTimeout(promise, label, timeout = 10000) {
	let timer;
	try {
		return await Promise.race([
			promise,
			new Promise((_, reject) => {
				timer = setTimeout(() => {
					reject(new Error(`Timeout: ${label}`));
				}, timeout);
			})
		]);
	} finally {
		clearTimeout(timer);
	}
}
async function run() {
	const root = process.env.JLS_TEST_PROJECT;
	assert(root && fs.existsSync(root));
	const evidence = [];
	const record = (message) => {
		evidence.push(message);
		console.log(message);
	};
	const config = vscode.workspace.getConfiguration("jlscript");
	await config.update("compilerPath", process.env.JLS_EXECUTABLE, vscode.ConfigurationTarget.Workspace);
	await config.update("runMode", "terminal", vscode.ConfigurationTarget.Workspace);
	const extension = vscode.extensions.getExtension("EohLczin.jlscripter");
	assert(extension);
	await extension.activate();
	await delay(500);
	const terminals = new Set();
	let profileManager;
	async function open(name, source) {
		const file = path.join(root, name);
		fs.writeFileSync(file, source, "utf8");
		const document = await vscode.workspace.openTextDocument(file);
		await vscode.window.showTextDocument(document);
		return document;
	}
	try {
		// 1. Native execution and persistent JLShell.
		await open("primeiro ação.jls", 'import #file\nva persistentNumber=40\nfile.escrever("first.txt", "REAL_EXECUTION")\n');
		const first = await vscode.commands.executeCommand("jls.executarNoJLShell");
    assert(first.requested, first.message || "The explicit JLShell command must use the persistent JLShell");
		terminals.add(first.terminal);
		await withTimeout(first.completion, "first native execution");
		assert.equal(fs.readFileSync(path.join(root, "first.txt"), "utf8"), "REAL_EXECUTION");
		assert.equal(first.terminal.name, "JLShell");
		assert(first.terminal.creationOptions.shellArgs.includes("-NoExit"));
		record("PASS: explicit JLShell command -> persistent shell, native handshake and real file execution");
		// 2. Unicode paths and persistent variables.
		await open("segundo $(literal) ação.jls", 'file.escrever("second.txt", persistentNumber+2)\n');
		const second = await vscode.commands.executeCommand("jls.executarNoJLShell");
		assert.strictEqual(first.terminal, second.terminal);
		await withTimeout(second.completion, "persistent execution");
		assert.equal(fs.readFileSync(path.join(root, "second.txt"), "utf8"), "42");
		record("PASS: Unicode/space/shell-metacharacter path, same terminal and persistent variable across files");
		// 3. Actual Unicode chat input.
		await open("chat real.jls", 'file.escrever("chat-ready.txt", "READY")\nva response=chat("Nome? ")\nmostrar(response)\nfile.escrever("chat-result.txt", response)\n');
		const chat = await vscode.commands.executeCommand("jls.executarNoJLShell");
		await until(
			() => fs.existsSync(path.join(root, "chat-ready.txt")), "chat ready");
		chat.terminal.sendText("Lúcas ação 🧪", true);
		await withTimeout(chat.completion, "Unicode chat completion");
		assert.equal(fs.readFileSync(path.join(root, "chat-result.txt"), "utf8"), "Lúcas ação 🧪");
		record("PASS: actual chat input in VS Code PTY with accents and emoji");
		// 4. Native time cancellation.
		await open("espera.jls", 'file.escrever("wait-ready.txt", "READY")\nesperar(60000)\n');
		const wait = await vscode.commands.executeCommand("jls.executarNoJLShell");
		await until(
			() => fs.existsSync(path.join(root, "wait-ready.txt")), "wait ready");
		assert.strictEqual(await withTimeout(vscode.commands.executeCommand("jls.parar"), "stop acknowledgement"), true);
		await withTimeout(assert.rejects(wait.completion, { exitCode: 130 }), "time cancellation completion");
		assert(vscode.window.terminals.includes(first.terminal), "Stop must preserve the shell process");
		record("PASS: stop interrupts the runtime and preserves the JLShell");
		// 5. Native input cancellation with detailed diagnostics.
		record("DEBUG: preparando teste de cancelamento de ler()");
		await open("entrada interrompida.jls", 'file.escrever("input-stop-ready.txt", "READY")\nva canceledInput=ler("Cancelar entrada: ")\n');
		record("DEBUG: solicitando execucao do arquivo de entrada");
		const blockedInput = await withTimeout(vscode.commands.executeCommand("jls.executarNoJLShell"), "inicio da execucao de ler()");
		assert(blockedInput.requested);
		assert.strictEqual(blockedInput.terminal, first.terminal);
		// Observe the completion immediately to avoid unhandled rejections.
		const inputCompletion = blockedInput.completion.then(
			(value) => ({
				success: true,
				value
			}),
			(error) => ({
				success: false,
				error
			}));
		record("DEBUG: execucao solicitada");
		await until(
			() => fs.existsSync(path.join(root, "input-stop-ready.txt")), "input stop ready");
		record("DEBUG: marcador de entrada encontrado");
		record("DEBUG: solicitando cancelamento de ler()");
		const stopResult = await withTimeout(vscode.commands.executeCommand("jls.parar"), "comando jls.parar durante ler()");
		record(`DEBUG: comando parar retornou: ${String(stopResult)}`);
		assert.strictEqual(stopResult, true, "Stop must acknowledge the request");
		record("DEBUG: aguardando confirmacao do runtime");
		const inputResult = await withTimeout(inputCompletion, "runtime nao concluiu o cancelamento de ler()");
		assert.strictEqual(inputResult.success, false, "Canceled input must reject its execution");
		record(`DEBUG: runtime confirmou cancelamento; exitCode=${inputResult.error?.exitCode}`);
		assert.strictEqual(inputResult.error?.exitCode, 130, "Canceled input must return exit code 130");
		assert(vscode.window.terminals.includes(first.terminal), "Input cancellation must preserve the JLShell");
		record("PASS: stop cancels a real pending console input without closing the shell");
		await open("apos cancelamento.jls", 'file.escrever("after-cancel.txt", persistentNumber+2)\n');
		const recovered = await withTimeout(vscode.commands.executeCommand("jls.executarNoJLShell"), "execution after input cancellation");
		assert.strictEqual(recovered.terminal, first.terminal);
		await withTimeout(recovered.completion, "completion after input cancellation");
		assert.strictEqual(fs.readFileSync(path.join(root, "after-cancel.txt"), "utf8"), "42");
		record("PASS: execution and persistent variables survive input cancellation");
		// 6. Native UI cancellation.
		await open("janela interrompida.jls", 'import #ui\nva stoppedWindow=ui.window()\nstoppedWindow.title("JLShell - Teste de interrupcao UI")\nstoppedWindow.ui({ p("UI real") })\nfile.escrever("ui-stop-ready.txt", "READY")\nstoppedWindow.open()\n');
		const windowRun = await vscode.commands.executeCommand("jls.executarNoJLShell");
		let windowFinished = false;
		windowRun.completion.then(
			() => {
				windowFinished = true;
			},
			() => {
				windowFinished = true;
			});
		await until(
			() => fs.existsSync(path.join(root, "ui-stop-ready.txt")), "native UI ready");
		await delay(200);
		assert(!windowFinished, "Native UI must remain running until stopped");
		assert.strictEqual(await withTimeout(vscode.commands.executeCommand("jls.parar"), "stop acknowledgement"), true);
		await withTimeout(assert.rejects(windowRun.completion, { exitCode: 130 }), "UI cancellation completion");
		assert(vscode.window.terminals.includes(first.terminal));
		record("PASS: stop closes the actual native UI and preserves the JLShell");
		// 7. Scrollback and continued execution.
		first.terminal.show(false);
		first.terminal.sendText('para (va i=0; i<180; i++) { mostrar(i) } file.escrever("scroll-ready.txt", "READY")', true);
		await until(
			() => fs.existsSync(path.join(root, "scroll-ready.txt")), "scrollback generated");
		await vscode.commands.executeCommand("workbench.action.terminal.scrollUp");
		await vscode.commands.executeCommand("workbench.action.terminal.scrollUp");
		first.terminal.sendText('file.escrever("scroll-input-result.txt", persistentNumber+2)', true);
		await until(
			() => written(root, "scroll-input-result.txt", "42"), "input after scrolling");
		assert.equal(fs.readFileSync(path.join(root, "scroll-input-result.txt"), "utf8"), "42");
		record("PASS: actual VS Code scrollback, continued typing and real execution after scroll");
		// 8. Clear and Ctrl+L.
		first.terminal.sendText("clear", true);
		await delay(250);
		first.terminal.sendText('file.escrever("clear-result.txt", persistentNumber+2)', true);
		await until(
			() => written(root, "clear-result.txt", "42"), "execution after clear");
		assert.equal(fs.readFileSync(path.join(root, "clear-result.txt"), "utf8"), "42");
		first.terminal.sendText("\x0c", false);
		await delay(250);
		first.terminal.sendText('file.escrever("ctrl-l-result.txt", persistentNumber+3)', true);
		await until(
			() => written(root, "ctrl-l-result.txt", "43"), "execution after Ctrl+L");
		assert.equal(fs.readFileSync(path.join(root, "ctrl-l-result.txt"), "utf8"), "43");
		record("PASS: clear and Ctrl+L in the real VS Code PTY preserve input and variables");
		// 9. Optional visual inspection.
		if (process.env.JLS_TEST_UI === "1") {
			first.terminal.sendText('va nome = "JLScript"', false);
			record("VISUAL: JLShell cursor/highlight available for inspection for 60 seconds");
			await delay(60000);
		}
		// 10. Return to the parent PowerShell.
		first.terminal.sendText("sair", true);
		await delay(750);
		assert(vscode.window.terminals.includes(first.terminal), "sair must preserve the parent terminal");
		first.terminal.sendText("[IO.File]::WriteAllText('parent-shell.txt', 'PARENT_ALIVE')", true);
		await until(
			() => fs.existsSync(path.join(root, "parent-shell.txt")), "PowerShell after sair");
		assert.equal(fs.readFileSync(path.join(root, "parent-shell.txt"), "utf8"), "PARENT_ALIVE");
		record("PASS: sair returns to a usable PowerShell without closing the terminal");
		// 11. Close and recreate JLShell.
		first.terminal.dispose();
		await until(
			() => !vscode.window.terminals.includes(first.terminal), "terminal closed");
		const reopened = await vscode.commands.executeCommand("jls.abrirJLShell");
		assert.notStrictEqual(reopened.terminal, first.terminal);
		terminals.add(reopened.terminal);
		record("PASS: close and recreate the JLShell");
		// 12. Public terminal profile provider.
		const {
			JLShellManager
		} = require("../../vscode-extension-tools/execution/jlshell-manager");
		profileManager = new JLShellManager(vscode,
			() => process.env.JLS_EXECUTABLE, {
				appendLine() {}
			}, {});
		const contributed = await profileManager.profile();
		const profileTerminal = vscode.window.createTerminal(contributed.options);
		profileTerminal.show(false);
		terminals.add(profileTerminal);
		assert(profileTerminal.creationOptions.env.JLS_BRIDGE_PIPE, "profile must support frontend clearing too");
		await delay(500);
		profileTerminal.sendText("clear", true);
		await delay(250);
		profileTerminal.sendText('import #file; file.escrever("profile-clear.txt", "PROFILE_ALIVE")', true);
		await until(
			() => fs.existsSync(path.join(root, "profile-clear.txt")), "profile after clear");
		assert.equal(fs.readFileSync(path.join(root, "profile-clear.txt"), "utf8"), "PROFILE_ALIVE");
		record("PASS: JLShell profile provider opens a real terminal with authenticated clear support");
		if (process.env.JLSHELL_TEST_EXECUTABLE) {
			const tools = vscode.extensions.getExtension("EohLczin.jlscript-tools");
			assert(tools.packageJSON.contributes.terminal.profiles.some(profile => profile.id === "jls.shell.independent"));
			await config.update("shellPath", process.env.JLSHELL_TEST_EXECUTABLE, vscode.ConfigurationTarget.Workspace);
			const native = await vscode.commands.executeCommand("jls.abrirJLShellIndependente");
			assert(native && native.name === "JLShell Independente");
			terminals.add(native);
			assert.equal(native.creationOptions.shellPath, process.env.JLSHELL_TEST_EXECUTABLE);
			await native.processId;
			native.sendText('echo STANDALONE> independent-shell.txt', true);
			await until(() => {
				const filename = path.join(root, "independent-shell.txt");
				return fs.existsSync(filename) && fs.readFileSync(filename, "utf8").trim() === "STANDALONE";
			}, "standalone executes directly in the VS Code terminal");
			native.sendText("sair", true);
			await until(() => !vscode.window.terminals.includes(native), "standalone exits cleanly");
			record("PASS: independent JLShell profile and real VS Code terminal execution");
		}
		record("PASS: all JLShell integration tests completed");
	} catch (error) {
		record(`FAIL: ${error.message}`);
		console.error(error.stack || error);
		throw error;
	} finally {
		fs.writeFileSync(path.join(root, "jlshell-verification.txt"), evidence.join("\n") + "\n", "utf8");
		for (const terminal of terminals) {
			terminal.dispose();
		}
		profileManager?.dispose();
	}
}
module.exports = {
	run
};
