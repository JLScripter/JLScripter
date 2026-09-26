const vscode=require("vscode");


function verificar(document)
{

let erros=[];


let texto =
document.getText();



let abrir =
(texto.match(/{/g)||[]).length;


let fechar =
(texto.match(/}/g)||[]).length;



if(abrir !== fechar)
{


let ultimo =
new vscode.Position(
0,0
);


let range =
new vscode.Range(
ultimo,
ultimo
);



erros.push(
new vscode.Diagnostic(
range,
"Chaves { } não balanceadas",
vscode.DiagnosticSeverity.Error
)
);


}



return erros;

}


module.exports=verificar;