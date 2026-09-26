const vscode = require("vscode");
const path = require("path");
const fs = require("fs");


const completion = require("./language/completion");
const symbolParser = require("./language/parser");
const hover = require("./language/hover");
const verificar = require("./language/diagnostics");
const { JLScriptRunner } = require("./execution/jls-runner");

function exigirWorkspaceConfiavel()
{
    if (vscode.workspace.isTrusted !== false) return true;
    vscode.window.showWarningMessage(
        "A execução foi bloqueada porque este workspace ainda não é confiável. Revise os arquivos antes de permitir a execução de JLScript."
    );
    return false;
}

function resolverInterpretador()
{
    const config = vscode.workspace.getConfiguration("jlscript");
    const configurado = config.get("compilerPath") || "jls.exe";

    if(path.isAbsolute(configurado))
        return configurado;

    // A instalação oficial coloca o executável nesta pasta. Esse fallback
    // evita depender de reiniciar o VS Code depois de uma alteração no PATH.
    const instalado = path.join(
        process.env.LOCALAPPDATA || "",
        "Programs",
        "JLScript",
        "bin",
        "jls.exe"
    );

    if(fs.existsSync(instalado))
        return instalado;

    const instaladoLegado = path.join(process.env.LOCALAPPDATA || "", "JLScript", "jls.exe");
    if(fs.existsSync(instaladoLegado))
        return instaladoLegado;

    // Para instalações manuais, o Windows resolve jls.exe pelo PATH.
    return configurado;
}



function activate(context) {

    const jlsOutput = vscode.window.createOutputChannel("JLScript");
    const jlsRunner = new JLScriptRunner(vscode, resolverInterpretador, jlsOutput);
    let jlsAiTerminal = null;
    context.subscriptions.push(jlsOutput);
    context.subscriptions.push(jlsRunner);
    context.subscriptions.push(vscode.window.onDidCloseTerminal((terminal) => {
        if (terminal === jlsAiTerminal) jlsAiTerminal = null;
    }));


    // =====================================
    // EXECUTAR JLScript
    // =====================================


    const executar =
        vscode.commands.registerCommand(
            "jls.executar",

            async () => {

                if (!exigirWorkspaceConfiavel()) return;


                const editor =
                    vscode.window.activeTextEditor;



                if (!editor) {

                    vscode.window.showErrorMessage(
                        "Nenhum arquivo aberto."
                    );

                    return;

                }




                const document =
                    editor.document;




                if (document.isUntitled) {

                    vscode.window.showErrorMessage(
                        "Salve o arquivo antes de executar."
                    );

                    return;

                }





                if (document.isDirty) {
                    const saved = await document.save();
                    if (!saved) {
                        vscode.window.showErrorMessage("Não foi possível salvar o arquivo JLScript antes da execução.");
                        return;
                    }
                }





                if (document.languageId !== "jlscript" && path.extname(document.fileName).toLowerCase() !== ".jls") {

                    vscode.window.showErrorMessage(
                        "Este comando só executa arquivos .jls."
                    );

                    return;

                }





                // caminho do interpretador

                const exe = resolverInterpretador();

                // Se o usuário informou apenas "jls.exe",
                // usamos diretamente e deixamos o Windows procurar no PATH.
                const usarPath = !path.isAbsolute(exe);

                if (!usarPath && !fs.existsSync(exe)) {

                    vscode.window.showErrorMessage(
                        `Interpretador não encontrado:\n${exe}`
                    );

                    return;
                }





                await jlsRunner.execute(document);



            }

        );




    context.subscriptions.push(
        executar
    );

    // O modo assistido usa um único processo persistente. O próprio CLI abre o
    // arquivo, executa o runtime oficial, analisa o resultado e mantém jlsai>
    // disponível para perguntas e novas execuções.
    const executarIA =
        vscode.commands.registerCommand(
            "jls.executarIA",
            async () => {
                if (!exigirWorkspaceConfiavel()) return;
                const editor = vscode.window.activeTextEditor;

                if (!editor) {
                    vscode.window.showErrorMessage("Nenhum arquivo aberto.");
                    return;
                }

                if (editor.document.isUntitled) {
                    vscode.window.showErrorMessage("Salve o arquivo antes de executar com a JLS AI.");
                    return;
                }

                if (editor.document.languageId !== "jlscript" && path.extname(editor.document.fileName).toLowerCase() !== ".jls") {
                    vscode.window.showErrorMessage("Executar JLSAI está disponível para arquivos JLScript.");
                    return;
                }

                if (editor.document.isDirty) {
                    const saved = await editor.document.save();
                    if (!saved) {
                        vscode.window.showErrorMessage("Não foi possível salvar o arquivo JLScript antes da execução.");
                        return;
                    }
                }

                const exe = resolverInterpretador();
                const usarPath = !path.isAbsolute(exe);
                if (!usarPath && !fs.existsSync(exe)) {
                    vscode.window.showErrorMessage(`JLScripter nao encontrado:\n${exe}`);
                    return;
                }

                const arquivo = editor.document.fileName;
                if (!jlsAiTerminal) {
                    jlsAiTerminal = vscode.window.createTerminal({
                        name: "JLSAI",
                        cwd: path.dirname(arquivo),
                        shellPath: exe,
                        shellArgs: ["ai", "--run", arquivo],
                    });
                    jlsAiTerminal.show(true);
                    return;
                }

                jlsAiTerminal.show(true);
                const caminhoComBarras = arquivo.replace(/\\/g, "/").replace(/"/g, '\\"');
                jlsAiTerminal.sendText(`.run "${caminhoComBarras}"`, true);
            }
        );

    context.subscriptions.push(executarIA);

    const acompanharIA = vscode.commands.registerCommand("jls.acompanharIA", () => {
        if (!exigirWorkspaceConfiavel()) return;
        const editor = vscode.window.activeTextEditor;
        if (!editor || editor.document.languageId !== "jlscript") {
            vscode.window.showErrorMessage("Abra um arquivo .jls para a JLS_AI acompanhar.");
            return;
        }
        const exe = resolverInterpretador();
        const file = editor.document.fileName.replace(/"/g, '\\"');
        const terminal = vscode.window.createTerminal({ name: "JLS_AI ao vivo", cwd: path.dirname(file) });
        const command = !path.isAbsolute(exe)
            ? `${exe} ai watch "${file}"`
            : process.platform === "win32" ? `& "${exe}" ai watch "${file}"` : `"${exe}" ai watch "${file}"`;
        terminal.show(true);
        terminal.sendText(command, true);
    });
    context.subscriptions.push(acompanharIA);

    const compilar =
        vscode.commands.registerCommand(
            "jls.compilar",

            async () => {
                await vscode.commands.executeCommand("jls.executar");
            }
        );

    context.subscriptions.push(
        compilar
    );






    // =====================================
    // AUTOCOMPLETE
    // =====================================


    const auto =
        vscode.languages.registerCompletionItemProvider(

            {
                language: "jlscript"
            },

            completion,

            ".",
            "#",
            " ",
            "("

        );



    context.subscriptions.push(auto);

    // O índice de símbolos é invalidado somente quando um documento JLScript
    // muda ou fecha; o provider não reanalisa arquivos do projeto inteiro.
    context.subscriptions.push(
        vscode.workspace.onDidChangeTextDocument((event) => {
            if (event.document.languageId === "jlscript") symbolParser.clear(event.document);
        }),
        vscode.workspace.onDidCloseTextDocument((document) => {
            if (document.languageId === "jlscript") symbolParser.clear(document);
        })
    );






    // =====================================
    // HOVER
    // =====================================


    const hoverProvider =
        vscode.languages.registerHoverProvider(

            {
                language: "jlscript"
            },

            hover

        );



    context.subscriptions.push(
        hoverProvider
    );






    // =====================================
    // DIAGNOSTICO
    // =====================================


    const diagnostics =
        vscode.languages.createDiagnosticCollection(
            "jls"
        );



    context.subscriptions.push(
        diagnostics
    );





    function atualizar(document) {

        if (document.languageId !== "jlscript")
            return;


        diagnostics.set(

            document.uri,

            verificar(document)

        );

    }





    vscode.workspace.onDidOpenTextDocument(
        atualizar
    );




    vscode.workspace.onDidChangeTextDocument(

        evento => {

            atualizar(
                evento.document
            );

        }

    );





    console.log(
        ">> JLScript carregada"
    );


}




function deactivate() { }



module.exports =
{
    activate,
    deactivate
};
