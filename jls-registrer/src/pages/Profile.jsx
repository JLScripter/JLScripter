import { useMemo, useState } from "react";
import { Badge, Button, EmptyState, Icon, Modal, PageHeading } from "../components/ui";
import { formatDate } from "../lib/api";

export default function ProfilePage({
  session,
  account,
  health,
  mutate,
  setSession,
  signIn,
  notify,
  logout,
}) {
  const [busy, setBusy] = useState(false);
  const [tab, setTab] = useState("perfil");
  const [creating, setCreating] = useState(false);
  const [createdToken, setCreatedToken] = useState(null);
  const [revoke, setRevoke] = useState(null);
  const [tokenBusy, setTokenBusy] = useState(false);

  const authMode = health?.authentication?.mode || "local";
  const providerLabel = useMemo(() => {
    if (authMode === "managed") return "Login gerenciado";
    const providers = Array.isArray(health?.providers) ? health.providers : [];
    if (!providers.length) return "Conta local";
    return `Provedores: ${providers.map((p) => p.label || p.id || p).join(", ")}`;
  }, [authMode, health?.providers]);

  async function update(e) {
    e.preventDefault();
    setBusy(true);
    try {
      const result = await mutate("/profile", "PATCH", {
        name: new FormData(e.currentTarget).get("name"),
      });
      setSession((old) => ({ ...old, user: result.user }));
      notify("Perfil atualizado.");
    } catch (error) {
      notify(error.message);
    } finally {
      setBusy(false);
    }
  }

  async function createToken(e) {
    e.preventDefault();
    setTokenBusy(true);
    try {
      const result = await mutate("/tokens", "POST", {
        label: new FormData(e.currentTarget).get("label"),
      });
      setCreatedToken(result);
      setCreating(false);
      notify("Nova chave criada.");
    } catch (error) {
      notify(error.message);
    } finally {
      setTokenBusy(false);
    }
  }

  if (!session.user) {
    return (
      <>
        <PageHeading
          eyebrow="SEU PERFIL"
          title="Sua identidade no ecossistema JLScript."
          description="Perfil, conta, acesso e segurança ficam em um espaço separado das configurações visuais do aplicativo."
        />
        <EmptyState
          icon="User"
          title="Entre para abrir seu perfil."
          description="Depois do login, você pode revisar sua identidade, suas conexões e as opções da conta."
          action={<Button variant="primary" onClick={signIn}>Entrar na conta</Button>}
        />
      </>
    );
  }

  return (
    <>
      <PageHeading
        eyebrow="SEU PERFIL"
        title={session.user.name}
        description="Conta, acesso, terminais conectados e um resumo do seu workspace em um lugar próprio."
      />

      <div className="detail-tabs profile-tabs">
        {[
          ["perfil", "Perfil"],
          ["conta", "Conta"],
          ["seguranca", "Segurança"],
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

      <div className="profile-layout slim">
        <section className="profile-card compact">
          <div className="profile-hero-row compact">
            <span className="profile-avatar large">
              {session.user.name.slice(0, 1).toUpperCase()}
            </span>
            <div>
              <span className="eyebrow">CONTA PESSOAL</span>
              <h2>{session.user.name}</h2>
              <p>{session.user.email}</p>
            </div>
            <Badge tone="green">Conectada</Badge>
          </div>

          {tab === "perfil" ? (
            <>
              <form onSubmit={update} className="stack-form profile-form compact-form">
                <label>
                  Nome exibido
                  <input
                    key={session.user.name}
                    name="name"
                    defaultValue={session.user.name}
                    required
                    minLength={2}
                    maxLength={80}
                  />
                </label>
                <label>
                  E-mail da conta
                  <input value={session.user.email} readOnly />
                  <small>Seu e-mail é exibido apenas para você nesta área.</small>
                </label>
                <div className="form-actions left">
                  <Button variant="primary" type="submit" disabled={busy}>
                    {busy ? "Salvando…" : "Salvar perfil"}
                  </Button>
                  <Button icon="LogOut" type="button" onClick={logout}>Sair da conta</Button>
                </div>
              </form>

              <div className="profile-summary inline">
                <div className="profile-summary-card compact">
                  <Icon name="Package" size={18} />
                  <strong>{account.libraries.length}</strong>
                  <span>Bibliotecas publicadas</span>
                </div>
                <div className="profile-summary-card compact">
                  <Icon name="Globe" size={18} />
                  <strong>{account.deployments.length}</strong>
                  <span>Projetos de API</span>
                </div>
                <div className="profile-summary-card compact">
                  <Icon name="Terminal" size={18} />
                  <strong>{account.tokens.length}</strong>
                  <span>Conexões de terminal</span>
                </div>
              </div>
            </>
          ) : tab === "conta" ? (
            <div className="account-section-stack">
              <article className="profile-info-card compact-card">
                <div>
                  <span className="eyebrow">DADOS DA CONTA</span>
                  <h3>Conta e identificação</h3>
                  <p>Esses dados identificam você no Registry e no terminal conectado.</p>
                </div>
                <div className="info-pairs">
                  <div>
                    <small>Nome atual</small>
                    <strong>{session.user.name}</strong>
                  </div>
                  <div>
                    <small>E-mail</small>
                    <strong>{session.user.email}</strong>
                  </div>
                  <div>
                    <small>Forma de login</small>
                    <strong>{providerLabel}</strong>
                  </div>
                </div>
              </article>

              <article className="profile-info-card compact-card">
                <div>
                  <span className="eyebrow">ACESSO</span>
                  <h3>Senha e autenticação</h3>
                  <p>Área reservada para gerenciamento de senha, recuperação e autenticação extra.</p>
                </div>
                <div className="security-options-grid">
                  <div className="mini-option-card">
                    <strong>Senha</strong>
                    <p>
                      {authMode === "managed"
                        ? "Sua senha é controlada pelo provedor de autenticação conectado."
                        : "A senha é protegida pelo backend. A troca pode ser integrada aqui quando o endpoint existir."}
                    </p>
                    <Button disabled>
                      {authMode === "managed" ? "Gerenciada externamente" : "Troca de senha em breve"}
                    </Button>
                  </div>
                  <div className="mini-option-card">
                    <strong>Recuperação</strong>
                    <p>Espaço pensado para fluxo de recuperação da conta por e-mail ou provedor.</p>
                    <Button disabled>Configurar recuperação</Button>
                  </div>
                  <div className="mini-option-card">
                    <strong>Verificação extra</strong>
                    <p>Prepare a conta para 2FA, confirmação por dispositivo ou sessões confiáveis.</p>
                    <Button disabled>Ativar 2FA em breve</Button>
                  </div>
                </div>
              </article>
            </div>
          ) : (
            <div className="account-section-stack">
              <article className="profile-info-card compact-card">
                <div className="section-heading mini">
                  <div>
                    <h2>Conexões e terminais autorizados</h2>
                    <p>Revogue qualquer chave ou conexão que você não reconhecer.</p>
                  </div>
                  <Button icon="Plus" onClick={() => setCreating(true)}>
                    Nova chave
                  </Button>
                </div>

                {account.tokens.length ? (
                  <div className="token-list compact-list">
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
              </article>

              <article className="profile-info-card compact-card danger-zone">
                <div>
                  <span className="eyebrow">SEGURANÇA</span>
                  <h3>Zona de segurança</h3>
                  <p>Sessões por cookie HttpOnly e SameSite, validação de origem e proteção CSRF quando disponíveis.</p>
                </div>
                <div className="danger-actions">
                  <Button icon="LogOut" onClick={logout}>Sair desta conta</Button>
                  <Button variant="danger" disabled>Encerrar todas as sessões em breve</Button>
                </div>
              </article>
            </div>
          )}
        </section>
      </div>

      {creating && (
        <Modal
          title="Uma chave. Uma conexão segura."
          subtitle="Ela permite que o terminal autorizado opere na sua conta."
          onClose={() => setCreating(false)}
        >
          <form className="stack-form" onSubmit={createToken}>
            <label>
              Nome da conexão
              <input name="label" placeholder="Meu computador" required maxLength={80} />
            </label>
            <Button variant="primary" type="submit" disabled={tokenBusy}>
              {tokenBusy ? "Criando…" : "Criar chave"}
            </Button>
          </form>
        </Modal>
      )}

      {createdToken && (
        <Modal
          title="Guarde sua chave com cuidado."
          subtitle="Esta é a única vez que ela será exibida."
          onClose={() => setCreatedToken(null)}
        >
          <div className="secret-box">
            <code>{createdToken.token}</code>
          </div>
          <p className="form-note">
            Prefira o login pelo navegador do JLShell. Nunca coloque essa chave dentro de uma biblioteca publicada.
          </p>
          <Button variant="primary" onClick={() => setCreatedToken(null)}>
            Já guardei minha chave
          </Button>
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
