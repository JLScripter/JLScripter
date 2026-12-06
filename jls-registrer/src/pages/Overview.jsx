import { useState } from "react";
import { Badge, Button, CodeBlock, Icon } from "../components/ui";
import LibraryCard from "../components/LibraryCard";
export default function Overview({
  libraries,
  catalogTotal,
  account,
  session,
  go,
  viewLibrary,
}) {
  const [cliTab, setCliTab] = useState("terminal");
  return (
    <>
      <div className="welcome-line">
        <span>
          <span className="status-dot green" />
          UM NOVO LUGAR PARA O ECOSSISTEMA JLSCRIPT
        </span>
        <Badge tone="subtle">PREVIEW · 0.2</Badge>
      </div>
      <section className="hero">
        <div className="hero-copy">
          <div className="hero-kicker">
            <span />
            DO SEU TERMINAL. PARA O PRÓXIMO NÍVEL.
          </div>
          <h1>
            Construa local.
            <br />
            <span>Publique sem fronteiras.</span>
          </h1>
          <p>
            Um lugar para descobrir bibliotecas, compartilhar o que você cria e
            preparar suas APIs para o mundo. Tudo conectado ao JLScript.
          </p>
          <div className="hero-actions">
            <Button
              variant="primary"
              icon="Package"
              onClick={() => go("libraries")}
            >
              Explorar bibliotecas
              <Icon name="ArrowUpRight" size={16} />
            </Button>
            <Button
              variant="ghost"
              icon="Terminal"
              onClick={() => go("terminal")}
            >
              Conectar terminal
            </Button>
          </div>
          <div className="hero-footnote">
            <span className="mini-jl">JL</span>Português ou inglês. A mesma
            possibilidade.
          </div>
        </div>
        <div className="hero-terminal">
          <div className="terminal-titlebar">
            <span className="window-dots">
              <i />
              <i />
              <i />
            </span>
            <span>seu-projeto / terminal</span>
            <Icon name="Terminal" size={13} />
          </div>
          <div className="terminal-tabs">
            <button
              className={cliTab === "terminal" ? "active" : ""}
              onClick={() => setCliTab("terminal")}
            >
              Terminal
            </button>
            <button
              className={cliTab === "code" ? "active" : ""}
              onClick={() => setCliTab("code")}
            >
              api.jls
            </button>
            <span>JLScript 3.2</span>
          </div>
          {cliTab === "terminal" ? (
            <div className="terminal-body">
              <p className="terminal-comment">
                # Sua próxima ideia começa com uma conexão.
              </p>
              <div className="terminal-command">
                <span>❯</span>
                <code>jls-reg login --server http://127.0.0.1:5178</code>
              </div>
              <p>
                <span className="terminal-tick">↳</span> Conecte sua conta pelo
                navegador
              </p>
              <div className="terminal-command">
                <span>❯</span>
                <code>jls-reg status</code>
              </div>
              <p className="terminal-comment">
                # Um comando. Novas possibilidades.
              </p>
              <div className="terminal-prompt">
                <span>❯</span>
                <i />
              </div>
              <Badge dot tone="green">
                SEU CÓDIGO. SUA COMUNIDADE.
              </Badge>
            </div>
          ) : (
            <CodeBlock
              code={'import #api\n\nva app = api.servidor()\n\napp.get("/status", func(req, res) {\n    res.json({ online: true })\n})'}
              filename="api.jls"
            />
          )}
          <div className="terminal-bottom">
            <span>
              <Icon name="Code2" size={12} /> CLI complementar · acesso
              autenticado
            </span>
            <button onClick={() => go("terminal")}>
              Ver guia <Icon name="ArrowUpRight" size={12} />
            </button>
          </div>
        </div>
      </section>
      <section className="stats-grid" aria-label="Resumo real do workspace">
        {[
          [
            "Package",
            catalogTotal ?? libraries.length,
            "Bibliotecas no catálogo",
            "Nativas + comunidade",
            "mint",
          ],
          [
            "Upload",
            account.libraries.length,
            "Suas publicações",
            session.user ? "Publicações da sua conta" : "Entre para começar",
            "blue",
          ],
          [
            "Globe",
            account.deployments.length,
            "Projetos de API",
            "Rascunhos salvos · sem runner",
            "violet",
          ],
          [
            "Terminal",
            account.tokens.length,
            "Conexões de terminal",
            session.user
              ? "Chaves ativas da sua conta"
              : "Seu fluxo, conectado",
            "orange",
          ],
        ].map(([icon, n, label, detail, color]) => (
          <div className="stat-card" key={label}>
            <div className="stat-top">
              <span>{label}</span>
              <Icon name={icon} className={color} size={17} />
            </div>
            <strong>
              {String(n).padStart(2, "0")}
              <span>
                {n === 0 ? "—" : <Icon name="ArrowUpRight" size={17} />}
              </span>
            </strong>
            <small>{detail}</small>
          </div>
        ))}
      </section>
      <section className="featured-section">
        <div className="section-heading">
          <div>
            <span className="eyebrow">FEITO PARA CONSTRUIR</span>
            <h2>Pequenas peças. Grandes possibilidades.</h2>
            <p>
              Veja o que já foi publicado de verdade no Registry.
            </p>
          </div>
          <Button variant="ghost" onClick={() => go("libraries")}>
            Ver todas
            <Icon name="ArrowRight" size={15} />
          </Button>
        </div>
        <div className="library-grid featured">
          {libraries.slice(0, 6).map((l) => (
            <LibraryCard key={l.id} library={l} onOpen={viewLibrary} />
          ))}
        </div>
      </section>
      <section className="workflow-strip">
        <span className="workflow-icon">
          <Icon name="Link2" size={24} />
        </span>
        <div>
          <h3>Do arquivo .jls para uma nova possibilidade.</h3>
          <p>Conecte, publique e acompanhe tudo em um só lugar.</p>
        </div>
        <button onClick={() => go("terminal")}>
          Conheça o fluxo <Icon name="ArrowRight" size={16} />
        </button>
        <span className="strip-decoration">{"{ }"}</span>
      </section>
    </>
  );
}
