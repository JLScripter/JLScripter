import { useEffect, useState } from "react";
import { request, formatDate } from "../lib/api";
import { Badge, Button, CodeBlock, CopyButton, Icon } from "../components/ui";
export default function LibraryDetail({ library: l, back, go }) {
  const [tab, setTab] = useState("overview"),
    [versions, setVersions] = useState([]),
    [source, setSource] = useState(l.code || ""),
    [error, setError] = useState("");
  useEffect(() => {
    setSource(l.code || "");
    setError("");
    if (l.official === false) {
      const controller = new AbortController();
      Promise.all([
        request(`/libraries/${l.id}/versions`, { signal: controller.signal }),
        request(`/libraries/${l.id}?version=${encodeURIComponent(l.version)}`, {
          signal: controller.signal,
        }),
      ])
        .then(([v, d]) => {
          if (!controller.signal.aborted) {
            setVersions(v.versions);
            setSource(d.library.code);
          }
        })
        .catch((e) => {
          if (!controller.signal.aborted) setError(e.message);
        });
      return () => controller.abort();
    }
  }, [l.id, l.official, l.version]);
  const command =
    l.official === false
      ? `jls-reg download ${l.id} --version ${l.version}`
      : `import ${l.name}`;
  return (
    <>
      <button className="back-button" onClick={back}>
        <Icon name="ArrowLeft" size={15} />
        Voltar às bibliotecas
      </button>
      <section className="detail-heading">
        <span className={`module-icon large ${l.color}`}>
          <Icon name={l.icon} size={34} />
        </span>
        <div>
          <div className="detail-title">
            <h1>{l.name}</h1>
            <Badge tone="subtle">v{l.version}</Badge>
            {l.official !== false && (
              <Badge tone="green">
                <Icon name="ShieldCheck" size={12} />
                Oficial
              </Badge>
            )}
          </div>
          <p>{l.description}</p>
          <div className="detail-meta">
            <span>Por {l.author || "Equipe JLScript"}</span>
            <span>·</span>
            <span>{l.category}</span>
          </div>
        </div>
      </section>
      <div className="detail-tabs">
        {[
          ["overview", "Visão geral"],
          ["documentation", "Como usar"],
          ["versions", "Versões"],
        ].map(([id, label]) => (
          <button
            className={tab === id ? "active" : ""}
            onClick={() => setTab(id)}
            key={id}
          >
            {label}
          </button>
        ))}
      </div>
      <div className="detail-layout">
        <article className="detail-content">
          {tab === "overview" ? (
            <>
              <span className="eyebrow">MENOS ATRITO. MAIS CONSTRUÇÃO.</span>
              <h2>{l.name}, no seu próximo projeto.</h2>
              <p>{l.details}</p>
              <h3>Um começo simples</h3>
              {error ? (
                <p className="form-error" role="alert">
                  {error}
                </p>
              ) : source ? (
                <CodeBlock code={source} filename={`${l.id}.jls`} />
              ) : (
                <p>Carregando código do backend…</p>
              )}
              <div className="info-callout compact">
                <Icon name="BookOpen" size={18} />
                <p>
                  {l.official !== false
                    ? "Esta biblioteca já faz parte do runtime JLScript. Não é necessário instalar pelo registro."
                    : "Código publicado pela comunidade. Revise a origem e o conteúdo antes de executar. O registro não certifica a segurança de pacotes enviados."}
                </p>
              </div>
            </>
          ) : tab === "documentation" ? (
            <>
              <h2>Do import à execução.</h2>
              <p>
                {l.official !== false
                  ? "Instale o runtime JLScript 3.2.0, crie um arquivo .jls e use o exemplo abaixo."
                  : "Baixe o código, revise o arquivo e importe-o a partir do caminho local no seu projeto."}
              </p>
              {error ? (
                <p className="form-error" role="alert">
                  {error}
                </p>
              ) : source ? (
                <CodeBlock code={source} filename="exemplo.jls" />
              ) : (
                <p>Carregando código do backend…</p>
              )}
              <h3>Execute no terminal</h3>
              <CodeBlock code="jls run exemplo.jls" filename="terminal" />
              <p>{l.details}</p>
              <Button icon="Terminal" onClick={() => go("terminal")}>
                Conhecer a CLI do registro
              </Button>
            </>
          ) : (
            <>
              <h2>Histórico de versões</h2>
              {l.official !== false ? (
                <div className="version-row">
                  <Badge tone="green">Runtime {l.version}</Badge>
                  <p>
                    Distribuída com o runtime. Consulte as notas oficiais do
                    JLScript para o histórico completo.
                  </p>
                </div>
              ) : (
                versions.map((v) => (
                  <div className="version-row" key={v.version}>
                    <strong>{v.version}</strong>
                    <time>{formatDate(v.created)}</time>
                    <a
                      className="text-button"
                      href={`/api/libraries/${l.id}/versions/${v.version}/source`}
                    >
                      Baixar código <Icon name="ArrowUpRight" size={13} />
                    </a>
                    <code className="hash-text">SHA-256 {v.sha256}</code>
                  </div>
                ))
              )}
            </>
          )}
        </article>
        <aside className="detail-aside">
          <section>
            <h3>
              {l.official === false
                ? "Baixar biblioteca"
                : "Adicionar ao seu código"}
            </h3>
            <div className="install-command">
              <code>{command}</code>
              <CopyButton value={command} compact />
            </div>
            <p>
              {l.official === false
                ? "É necessário conectar a CLI ao backend."
                : "Disponível no runtime, sem download adicional."}
            </p>
          </section>
          <section>
            <h3>Sobre a biblioteca</h3>
            <dl>
              <dt>Origem</dt>
              <dd>{l.official === false ? "Comunidade" : "Runtime nativo"}</dd>
              <dt>Versão</dt>
              <dd>{l.version}</dd>
              <dt>Categoria</dt>
              <dd>{l.category}</dd>
              <dt>Linguagem</dt>
              <dd>JLScript · PT / EN</dd>
            </dl>
            <div className="tags">
              {l.tags?.map((t) => (
                <span key={t}>{t}</span>
              ))}
            </div>
          </section>
          <section className="aside-note">
            <Icon name="ShieldCheck" size={21} />
            <strong>Transparência por padrão.</strong>
            <p>
              Sem contadores inventados. Sem promessas de compatibilidade além
              do runtime disponível.
            </p>
          </section>
        </aside>
      </div>
    </>
  );
}
