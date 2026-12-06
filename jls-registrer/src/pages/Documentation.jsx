import { Button, CodeBlock, Icon, PageHeading } from "../components/ui";
import { COMMANDS } from "../../shared/contract.mjs";
export default function Docs({ go }) {
  return (
    <>
      <PageHeading
        eyebrow="UM COMEÇO, SEM COMPLICAÇÃO"
        title="Do seu jeito. Em JLScript."
        description="O que você precisa para começar a construir e compartilhar."
      />
      <div className="docs-grid">
        <article className="guide-card">
          <span className="step-number">01</span>
          <h2>Prepare seu ambiente.</h2>
          <p>
            Tenha Node.js 24 ou superior para o registro e o runtime JLScript
            para executar arquivos .jls.
          </p>
          <CodeBlock
            code={
              "npm install\nnpm run dev\n\n# Em outro terminal\nnode cli/index.mjs login --server http://127.0.0.1:5178"
            }
            filename="terminal"
          />
        </article>
        <article className="guide-card">
          <span className="step-number">02</span>
          <h2>Compartilhe uma biblioteca.</h2>
          <p>
            Publique código autoral em uma versão imutável. O backend armazena o
            arquivo e calcula seu SHA-256.
          </p>
          <CodeBlock
            code={
              'node cli/index.mjs publish minha-lib.jls \\\n  --name minha-lib --version 1.0.0 \\\n  --description "Minha biblioteca em JLScript"'
            }
            filename="terminal"
          />
        </article>
        <article className="guide-card">
          <span className="step-number">03</span>
          <h2>Prepare sua API.</h2>
          <p>
            Teste a API no runtime local. O registro salva o código, mas
            hospedagem 24h requer infraestrutura própria.
          </p>
          <CodeBlock
            code={
              "jls run api.jls\nnode cli/index.mjs deploy api.jls --name minha-api"
            }
            filename="terminal"
          />
        </article>
        <article className="guide-card">
          <span className="step-number">04</span>
          <h2>Segurança não é opcional.</h2>
          <p>
            Senhas com scrypt, sessões HttpOnly, proteção CSRF, versões
            imutáveis e chaves revogáveis. Código de terceiros nunca é executado
            no processo do registro.
          </p>
          <Button icon="Settings" onClick={() => go("settings")}>
            Abrir configurações
          </Button>
          <p>
            Google, GitHub e Facebook precisam de aplicações OAuth configuradas
            no servidor. Não envie tokens ou senhas pelo chat.
          </p>
        </article>
      </div>
      <div className="info-callout">
        <Icon name="Link2" />
        <div>
          <strong>Sobre os comandos</strong>
          <p>
            <code>jlsr</code> e <code>jls-registry</code> são os comandos
            oficiais deste backend. <code>jls-reg</code> permanece como alias de
            compatibilidade. Execute <code>npm link</code> na pasta do registro
            para disponibilizá-la no terminal. O CLI nativo <code>jls</code> não
            é alterado por este site.
          </p>
        </div>
      </div>
      <section className="guide-card">
        <h2>Site e terminal, o mesmo estado.</h2>
        <p>
          O cliente HTTP compartilhado consulta /api/v1. Eventos autenticados
          atualizam o site após alterações feitas pelo terminal. Operações
          indisponíveis retornam um erro explícito e não alteram o estado.
        </p>
        <CodeBlock
          filename="Comandos oficiais"
          code={COMMANDS.map((c) => `# ${c.description}\n${c.syntax}`).join(
            "\n\n",
          )}
        />
      </section>
    </>
  );
}
