import { useState } from "react";
import {
  Badge,
  Button,
  CodeBlock,
  CopyButton,
  EmptyState,
  Icon,
  Modal,
  PageHeading,
} from "../components/ui";
import { formatDate } from "../lib/api";

function SourceForm({ kind, onClose, mutate, onSuccess }) {
  const [file, setFile] = useState(null),
    [code, setCode] = useState(""),
    [error, setError] = useState(""),
    [busy, setBusy] = useState(false);
  async function select(e) {
    const selected = e.target.files?.[0];
    if (!selected) return;
    if (!selected.name.endsWith(".jls") || selected.size > 512 * 1024) {
      setError("Escolha um arquivo .jls de até 512 KB.");
      return;
    }
    setFile(selected);
    setCode(await selected.text());
    setError("");
  }
  async function submit(e) {
    e.preventDefault();
    if (!file || !code.trim())
      return setError("Selecione um arquivo .jls com conteúdo.");
    setBusy(true);
    setError("");
    try {
      const fields = Object.fromEntries(new FormData(e.currentTarget));
      await mutate(kind === "publish" ? "/libs" : "/apis", "POST", {
        name: fields.name,
        ...(kind === "publish"
          ? { version: fields.version, description: fields.description }
          : { entry: file.name }),
        code,
      });
      onSuccess();
    } catch (e) {
      setError(e.message);
    } finally {
      setBusy(false);
    }
  }
  return (
    <Modal
      title={
        kind === "publish"
          ? "Uma ideia sua. Uma possibilidade de todos."
          : "Seu próximo projeto de API."
      }
      subtitle={
        kind === "publish"
          ? "Publique uma biblioteca .jls com uma versão imutável."
          : "Salve seu código como rascunho. Hospedagem ainda não configurada."
      }
      onClose={onClose}
      wide
    >
      <form className="stack-form" onSubmit={submit}>
        <div className="form-columns">
          <label>
            Nome do projeto
            <input
              name="name"
              required
              pattern="[a-z][a-z0-9_-]{1,63}"
              placeholder={
                kind === "publish" ? "minha-biblioteca" : "minha-api"
              }
              maxLength={64}
            />
            <small>
              Minúsculas, números e hífens. Pelo menos 2 caracteres.
            </small>
          </label>
          {kind === "publish" && (
            <label>
              Versão
              <input
                name="version"
                required
                placeholder="1.0.0"
                defaultValue="1.0.0"
                maxLength={60}
              />
            </label>
          )}
        </div>
        {kind === "publish" && (
          <label>
            O que ela faz?
            <textarea
              name="description"
              required
              minLength={10}
              maxLength={400}
              rows={2}
              placeholder="Explique a próxima possibilidade que sua biblioteca oferece."
            />
          </label>
        )}
        <label className="upload-zone">
          <Icon name="Upload" size={25} />
          <strong>{file ? file.name : "Escolha seu arquivo .jls"}</strong>
          <span>
            {file
              ? `${file.size.toLocaleString("pt-BR")} bytes · pronto para enviar`
              : "Até 512 KB · somente código JLScript"}
          </span>
          <input type="file" accept=".jls" onChange={select} />
        </label>
        {code && (
          <details className="source-preview">
            <summary>Revisar código antes de enviar</summary>
            <pre>{code}</pre>
          </details>
        )}
        <p className="form-note">
          <Icon name="ShieldCheck" size={15} />
          {kind === "publish"
            ? "O código ficará visível no catálogo. Publique apenas conteúdo que você pode compartilhar. Não envie credenciais."
            : "Nenhum código enviado será executado neste servidor. O projeto só poderá ficar online com um runner isolado."}
        </p>
        {error && (
          <p className="form-error" role="alert">
            {error}
          </p>
        )}
        <div className="form-actions">
          <Button type="button" onClick={onClose}>
            Cancelar
          </Button>
          <Button
            variant="primary"
            disabled={busy}
            type="submit"
            icon={busy ? "Loader2" : "Upload"}
          >
            {busy
              ? "Salvando…"
              : kind === "publish"
                ? "Publicar biblioteca"
                : "Salvar rascunho"}
          </Button>
        </div>
      </form>
    </Modal>
  );
}
export const PublishModal = (props) => <SourceForm {...props} kind="publish" />;
export const ProjectModal = (props) => <SourceForm {...props} kind="project" />;

export function TerminalPage({
  user,
  isConnect,
  cli,
  signIn,
  mutate,
  notify,
  backend,
}) {
  const [code, setCode] = useState(
      () => new URLSearchParams(location.search).get("code") || "",
    ),
    [busy, setBusy] = useState(false),
    [approved, setApproved] = useState(false);
  async function approve(e) {
    e.preventDefault();
    if (!user) return signIn();
    setBusy(true);
    try {
      await mutate("/cli/approve", "POST", { code });
      setApproved(true);
      notify("Terminal autorizado. Volte à janela onde iniciou o login.");
    } catch (e) {
      notify(e.message);
    } finally {
      setBusy(false);
    }
  }
  return (
    <>
      <PageHeading
        eyebrow="O FLUXO É SEU"
        title={
          isConnect
            ? "Uma conexão. Novas possibilidades."
            : "Seu terminal, conectado."
        }
        description="Publique sem sair de onde você escreve seu melhor código."
      />
      <section className="terminal-login-doc">
        <div>
          <span className="eyebrow">LOGIN DO TERMINAL JLS</span>
          <h2>Conecte o JLShell ao site sem copiar token na mão.</h2>
          <p>
            Rode o login no terminal. O JLShell gera um código temporário,
            abre esta página de autorização e recebe a chave somente depois da
            sua confirmação.
          </p>
        </div>
        <CodeBlock
          code={`jlsr login --server ${backend ? location.origin : "http://127.0.0.1:5178"}`}
          filename="JLShell"
        />
        <div className="terminal-login-steps">
          <span><strong>1</strong> Execute o comando no JLShell.</span>
          <span><strong>2</strong> Confira o código mostrado no terminal.</span>
          <span><strong>3</strong> Autorize aqui e volte ao terminal.</span>
        </div>
      </section>
      <div className="terminal-layout">
        <section>
          <div className="guide-card terminal-guide">
            <span className="eyebrow">UM FLUXO EM TRÊS PASSOS</span>
            <h2>
              Local para criar.
              <br />
              <span className="muted">Conectado para compartilhar.</span>
            </h2>
            <ol className="setup-steps">
              <li>
                <span>1</span>
                <div>
                  <strong>Conecte sua conta</strong>
                  <p>
                    A CLI gera um código temporário. Autorize a conexão no
                    navegador.
                  </p>
                </div>
              </li>
              <li>
                <span>2</span>
                <div>
                  <strong>Publique sua biblioteca</strong>
                  <p>
                    Envie um arquivo .jls, uma descrição e sua versão. O código
                    ganha um lugar no catálogo.
                  </p>
                </div>
              </li>
              <li>
                <span>3</span>
                <div>
                  <strong>Prepare o próximo deploy</strong>
                  <p>
                    Guarde sua API como rascunho. Hospedagem é uma etapa
                    separada, com infraestrutura real.
                  </p>
                </div>
              </li>
            </ol>
          </div>
          <CodeBlock code={cli} filename="terminal" />
          <p className="form-note">
            Use <code>node cli/index.mjs</code> no lugar de <code>jlsr</code>{" "}
            antes de executar <code>npm link</code>.
          </p>
        </section>
        <aside>
          <div className="connection-card">
            <span className="connection-symbol">
              <Icon name={approved ? "CheckCircle2" : "Link2"} size={30} />
            </span>
            <Badge dot tone={backend ? "green" : "amber"}>
              {backend ? "Backend conectado" : "Backend indisponível"}
            </Badge>
            <h2>{approved ? "Tudo conectado." : "Autorize seu terminal."}</h2>
            <p>
              {approved
                ? "Volte ao terminal. Ele receberá a chave uma única vez e concluirá a conexão."
                : "Informe o código exibido pela CLI. Autorize somente uma conexão que você iniciou."}
            </p>
            {!approved && (
              <form className="stack-form" onSubmit={approve}>
                <label>
                  Código de conexão
                  <input
                    autoComplete="off"
                    value={code}
                    onChange={(e) => setCode(e.target.value.toUpperCase())}
                    placeholder="ABCD1234"
                    maxLength={12}
                    required
                    className="device-code"
                  />
                </label>
                <p className="form-note">
                  Permissões: ler sua conta, publicar bibliotecas e salvar
                  projetos. Você poderá revogar em Configurações.
                </p>
                <Button
                  variant="primary"
                  type="submit"
                  disabled={busy}
                  icon={user ? "ShieldCheck" : "User"}
                >
                  {busy
                    ? "Autorizando…"
                    : user
                      ? "Autorizar terminal"
                      : "Entrar para autorizar"}
                </Button>
              </form>
            )}
          </div>
          <div className="aside-note standalone">
            <Icon name="Lock" size={20} />
            <strong>Sua chave fica com você.</strong>
            <p>
              O registro armazena apenas o hash da chave. Nunca publique tokens
              no código de uma biblioteca.
            </p>
          </div>
        </aside>
      </div>
    </>
  );
}
export function SettingsPage({
  session,
  account,
  mutate,
  signIn,
  notify,
  privacy,
  uiPrefs,
  setUiPrefs,
}) {
  const [tab, setTab] = useState("appearance"),
    [token, setToken] = useState(null),
    [creating, setCreating] = useState(false),
    [revoke, setRevoke] = useState(null),
    [busy, setBusy] = useState(false);

  const updateUi = (patch) => setUiPrefs((old) => ({ ...old, ...patch }));

  return (
    <>
      <PageHeading
        eyebrow="CONFIGURAÇÕES"
        title="Seu ambiente, suas regras."
        description="Ajuste aparência, comportamento, workspace, privacidade e conexões. Perfil agora tem uma área própria."
      />

      <div className="detail-tabs settings-tabs">
        {[
          ["appearance", "Aparência"],
          ["workspace", "Workspace"],
          ["security", "Segurança"],
        ].map(([id, label]) => (
          <button
            key={id}
            className={tab === id ? "active" : ""}
            onClick={() => setTab(id)}
          >
            {label}
          </button>
        ))}
      </div>

      {tab === "appearance" ? (
        <section className="settings-panel wide advanced-settings">
          <div className="section-heading">
            <div>
              <h2>Aparência e efeitos</h2>
              <p>O site não precisa parecer uma caverna para ter identidade.</p>
            </div>
            <Badge tone="green">Local</Badge>
          </div>

          <div className="settings-grid">
            <label className="setting-field">
              <span>Tema</span>
              <small>Escolha um visual claro, escuro suave ou siga o sistema.</small>
              <select value={uiPrefs.theme} onChange={(e) => updateUi({ theme: e.target.value })}>
                <option value="dark">Escuro suave</option>
                <option value="light">Claro</option>
                <option value="system">Seguir sistema</option>
              </select>
            </label>

            <label className="setting-field">
              <span>Efeitos visuais</span>
              <small>Controla brilho, profundidade e animações decorativas.</small>
              <select value={uiPrefs.effects} onChange={(e) => updateUi({ effects: e.target.value })}>
                <option value="full">Completos</option>
                <option value="subtle">Suaves</option>
                <option value="off">Desligados</option>
              </select>
            </label>

            <label className="setting-field">
              <span>Densidade</span>
              <small>Mais espaço para leitura ou interface mais compacta.</small>
              <select value={uiPrefs.density} onChange={(e) => updateUi({ density: e.target.value })}>
                <option value="comfortable">Confortável</option>
                <option value="compact">Compacta</option>
              </select>
            </label>

            <label className="setting-field">
              <span>Movimento</span>
              <small>Reduza animações sem desligar todos os efeitos visuais.</small>
              <select value={uiPrefs.motion} onChange={(e) => updateUi({ motion: e.target.value })}>
                <option value="full">Normal</option>
                <option value="reduced">Reduzido</option>
              </select>
            </label>
          </div>

          <div className="preference-row">
            <div>
              <strong>Brilho de destaque</strong>
              <p>Usa glow leve em elementos ativos e cards importantes.</p>
            </div>
            <button
              className={`toggle ${uiPrefs.glow ? "on" : ""}`}
              role="switch"
              aria-checked={uiPrefs.glow}
              onClick={() => updateUi({ glow: !uiPrefs.glow })}
            ><span /></button>
          </div>

          <div className="preference-row">
            <div>
              <strong>Sidebar recolhida por padrão</strong>
              <p>Guarda mais espaço para o conteúdo em telas grandes.</p>
            </div>
            <button
              className={`toggle ${uiPrefs.sidebarCollapsed ? "on" : ""}`}
              role="switch"
              aria-checked={uiPrefs.sidebarCollapsed}
              onClick={() => updateUi({ sidebarCollapsed: !uiPrefs.sidebarCollapsed })}
            ><span /></button>
          </div>

          <div className="preference-row">
            <div>
              <strong>Cookies e privacidade</strong>
              <p>Escolha o que pode ser salvo localmente neste navegador.</p>
            </div>
            <Button onClick={privacy}>Gerenciar cookies</Button>
          </div>
        </section>
      ) : tab === "workspace" ? (
        <section className="settings-panel wide advanced-settings">
          <div className="section-heading">
            <div>
              <h2>Workspace e comportamento</h2>
              <p>Preferências sincronizadas com o backend quando sua conta oferece suporte.</p>
            </div>
            <Badge>Revisão {account.settings?.revision || "—"}</Badge>
          </div>

          {account.settings ? (
            <form
              className="stack-form settings-backend-form"
              key={account.settings.revision}
              onSubmit={async (e) => {
                e.preventDefault();
                const fields = Object.fromEntries(new FormData(e.currentTarget));
                setBusy(true);
                try {
                  await mutate("/settings", "PATCH", {
                    revision: account.settings.revision,
                    ...fields,
                  });
                  notify("Configurações do workspace sincronizadas com o terminal.");
                } catch (error) {
                  notify(error.message);
                } finally {
                  setBusy(false);
                }
              }}
            >
              <div className="settings-grid">
                <label className="setting-field">
                  <span>Idioma preferido</span>
                  <small>Usado pelos clientes e integrações que respeitam essa preferência.</small>
                  <select name="language" defaultValue={account.settings.language}>
                    <option value="pt-BR">Português (Brasil)</option>
                    <option value="en-US">English (US)</option>
                  </select>
                </label>
                <label className="setting-field">
                  <span>Visibilidade inicial das APIs</span>
                  <small>Não publica nem executa código por conta própria.</small>
                  <select name="defaultVisibility" defaultValue={account.settings.defaultVisibility}>
                    <option value="PRIVATE">Privada</option>
                    <option value="PUBLIC">Pública</option>
                    <option value="UNLISTED">Não listada</option>
                  </select>
                </label>
              </div>
              <p className="form-note">
                Criptografia de artefatos continua indisponível nesta versão. Nenhum arquivo é apresentado como criptografado.
              </p>
              <Button type="submit" disabled={busy} variant="primary">
                {busy ? "Salvando…" : "Salvar no backend"}
              </Button>
            </form>
          ) : session.user ? (
            <div className="info-callout compact">
              <Icon name="Settings" />
              <p>O backend atual não retornou preferências sincronizáveis para esta conta.</p>
            </div>
          ) : (
            <EmptyState
              icon="User"
              title="Entre para sincronizar seu workspace."
              description="As preferências visuais continuam funcionando localmente sem login."
              action={<Button variant="primary" onClick={signIn}>Entrar</Button>}
            />
          )}
        </section>
      ) : (
        <section className="settings-panel wide">
          <div className="section-heading">
            <div>
              <h2>Conexões e chaves de acesso</h2>
              <p>Revogue qualquer terminal ou chave que você não reconheça.</p>
            </div>
            <Button icon="Plus" onClick={() => (session.user ? setCreating(true) : signIn())}>
              Nova chave
            </Button>
          </div>

          {account.tokens.length ? (
            <div className="token-list">
              {account.tokens.map((t) => (
                <article key={t.id}>
                  <span className="module-icon mint"><Icon name="KeyRound" /></span>
                  <div>
                    <strong>{t.label}</strong>
                    <small>
                      Criada {formatDate(t.created)} · {t.last_used ? `Último uso ${formatDate(t.last_used)}` : "Ainda não utilizada"}
                    </small>
                  </div>
                  <Button onClick={() => setRevoke(t)}>Revogar</Button>
                </article>
              ))}
            </div>
          ) : (
            <EmptyState
              icon="KeyRound"
              title="Nenhuma chave ativa."
              description="Conecte o JLShell ou crie uma chave de acesso. Ela será exibida uma única vez."
            />
          )}

          <div className="info-callout compact">
            <Icon name="ShieldCheck" />
            <p>Sessões por cookie HttpOnly e SameSite, validação de origem e token CSRF. Senhas protegidas pelo backend.</p>
          </div>
        </section>
      )}

      {creating && (
        <Modal
          title="Uma chave. Uma conexão segura."
          subtitle="Ela permite que o terminal autorizado opere na sua conta."
          onClose={() => setCreating(false)}
        >
          <form
            className="stack-form"
            onSubmit={async (e) => {
              e.preventDefault();
              setBusy(true);
              try {
                const result = await mutate("/tokens", "POST", {
                  label: new FormData(e.currentTarget).get("label"),
                });
                setToken(result);
                setCreating(false);
              } catch (error) {
                notify(error.message);
              } finally {
                setBusy(false);
              }
            }}
          >
            <label>
              Nome da conexão
              <input name="label" placeholder="Meu computador" required maxLength={80} />
            </label>
            <Button variant="primary" type="submit" disabled={busy}>Criar chave</Button>
          </form>
        </Modal>
      )}

      {token && (
        <Modal
          title="Guarde sua chave com cuidado."
          subtitle="Esta é a única vez que ela será exibida."
          onClose={() => setToken(null)}
        >
          <div className="secret-box">
            <code>{token.token}</code>
            <CopyButton value={token.token} />
          </div>
          <p className="form-note">
            Prefira o login pelo navegador do JLShell. Nunca coloque essa chave dentro de uma biblioteca publicada.
          </p>
          <Button variant="primary" onClick={() => setToken(null)}>Já guardei minha chave</Button>
        </Modal>
      )}

      {revoke && (
        <Modal
          title="Revogar esta conexão?"
          subtitle={`A chave “${revoke.label}” deixará de funcionar imediatamente.`}
          onClose={() => setRevoke(null)}
        >
          <div className="form-actions">
            <Button onClick={() => setRevoke(null)}>Cancelar</Button>
            <Button
              variant="danger"
              onClick={async () => {
                try {
                  await mutate(`/tokens/${revoke.id}`, "DELETE");
                  setRevoke(null);
                  notify("Conexão revogada.");
                } catch (error) {
                  notify(error.message);
                }
              }}
            >
              Revogar chave
            </Button>
          </div>
        </Modal>
      )}
    </>
  );
}

