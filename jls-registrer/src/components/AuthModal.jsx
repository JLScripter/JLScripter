import { useState } from "react";
import { request } from "../lib/api";
import { Button, Icon, Modal } from "./ui";
export default function AuthModal({
  providers = [],
  onClose,
  onSuccess,
  backend,
  authentication,
  pending,
  initialRegister = false,
}) {
  const [register, setRegister] = useState(initialRegister),
    [error, setError] = useState(""),
    [busy, setBusy] = useState(false);
  async function submit(e) {
    e.preventDefault();
    setBusy(true);
    setError("");
    try {
      const fields = Object.fromEntries(new FormData(e.currentTarget));
      const result = await request(
        pending
          ? "/auth/registration"
          : register
            ? "/auth/register"
            : "/auth/login",
        {
          method: "POST",
          data: fields,
          ...(pending ? { csrf: pending.csrf } : {}),
        },
      );
      onSuccess(result);
    } catch (e) {
      setError(e.message);
    } finally {
      setBusy(false);
    }
  }
  if (pending)
    return (
      <Modal
        title="Complete seu perfil no Registry"
        subtitle="Sua identidade foi confirmada pelo provedor. Crie seu perfil para autorizar o terminal."
        onClose={onClose}
      >
        <form onSubmit={submit} className="stack-form">
          <label>
            E-mail confirmado
            <input value={pending.email} readOnly />
          </label>
          <label>
            Nome no Registry
            <input
              name="name"
              defaultValue={pending.name}
              required
              minLength={2}
              maxLength={80}
            />
          </label>
          {error && (
            <p role="alert" className="form-error">
              {error}
            </p>
          )}
          <Button variant="primary" type="submit" disabled={busy}>
            {busy ? "Criando perfil…" : "Criar meu perfil"}
          </Button>
        </form>
      </Modal>
    );
  if (authentication?.mode === "managed") {
    const returnTo = location.pathname === "/connect" ? location.pathname + location.search : "/";
    return (
      <Modal title="Seu workspace, conectado." subtitle="Entre com a identidade segura do site. Depois, confirme seu nome no Registry." onClose={onClose}>
        <div className="stack-form">
          <p>O JLS Registrer não recebe sua senha do ChatGPT. A autenticação é feita pelo serviço de hospedagem, em uma página segura.</p>
          <a className="social-login" href={`/signin-with-chatgpt?return_to=${encodeURIComponent(returnTo)}`} target="_top">
            <Icon name="ShieldCheck" size={20} /> Entrar com ChatGPT <Icon name="ArrowRight" size={16} />
          </a>
          <p className="form-note">Google, GitHub e Facebook não estão configurados nesta hospedagem. O login por e-mail continua disponível no backend local, mas as contas locais não são transferidas automaticamente para o site.</p>
          <p className="auth-privacy"><Icon name="Lock" size={12} /> O terminal só é conectado depois da sua aprovação explícita no navegador.</p>
        </div>
      </Modal>
    );
  }
  return (
    <Modal
      title={
        register ? "Seu próximo projeto começa aqui." : "Bom ter você por aqui."
      }
      subtitle={
        register
          ? "Crie sua conta no JLS Registrer."
          : "Entre para cuidar do seu código, suas APIs e suas bibliotecas."
      }
      onClose={onClose}
    >
      <div className="social-buttons">
        {[
          { id: "google", label: "Google", mark: "G" },
          { id: "github", label: "GitHub", mark: "Github" },
          { id: "facebook", label: "Facebook", mark: "f" },
        ].map((p) => (
          <a
            key={p.id}
            className={`social-login ${!providers.includes(p.id) ? "unavailable" : ""}`}
            href={
              providers.includes(p.id)
                ? `/api/v1/auth/${p.id}?return_to=${encodeURIComponent(location.pathname === "/connect" ? location.pathname + location.search : "/")}`
                : undefined
            }
            onClick={(e) => {
              if (!providers.includes(p.id)) {
                e.preventDefault();
                setError(
                  `${p.label} precisa das credenciais OAuth do proprietário. O login por e-mail funciona quando o backend está ativo.`,
                );
              }
            }}
            onKeyDown={(e) => {
              if (
                !providers.includes(p.id) &&
                (e.key === "Enter" || e.key === " ")
              ) {
                e.preventDefault();
                e.currentTarget.click();
              }
            }}
            role="button"
            tabIndex={0}
          >
            <span className={`social-brand ${p.id}`}>
              {p.mark === "Github" ? <Icon name="Github" size={19} /> : p.mark}
            </span>
            Continuar com {p.label}
            {!providers.includes(p.id) && (
              <span className="setup-label">Configurar</span>
            )}
          </a>
        ))}
      </div>
      <div className="divider-label">
        <span />
        ou entre com seu e-mail
        <span />
      </div>
      <form onSubmit={submit} className="stack-form">
        {register && (
          <label>
            Seu nome
            <input
              name="name"
              autoComplete="name"
              placeholder="Como podemos chamar você?"
              minLength={2}
              maxLength={80}
              required
            />
          </label>
        )}
        <label>
          E-mail
          <input
            name="email"
            type="email"
            autoComplete="email"
            placeholder="voce@exemplo.com"
            required
            maxLength={254}
          />
        </label>
        <label>
          Senha
          <input
            name="password"
            type="password"
            autoComplete={register ? "new-password" : "current-password"}
            placeholder={register ? "Pelo menos 12 caracteres" : "Sua senha"}
            minLength={register ? 12 : 1}
            maxLength={128}
            required
          />
        </label>
        {error && (
          <p className="form-error" role="alert">
            {error}
          </p>
        )}
        {!backend && (
          <p className="form-note">
            Esta é a prévia do frontend. Execute <code>npm run dev</code> no
            projeto para usar o backend local.
          </p>
        )}
        <Button type="submit" variant="primary" disabled={busy}>
          {busy ? (
            <>
              <Icon name="Loader2" className="spin" />
              Aguarde...
            </>
          ) : register ? (
            "Criar minha conta"
          ) : (
            "Entrar na minha conta"
          )}
          <Icon name="ArrowRight" size={16} />
        </Button>
      </form>
      <p className="auth-switch">
        {register ? "Já tem uma conta?" : "Ainda não faz parte?"}{" "}
        <button
          onClick={() => {
            setRegister(!register);
            setError("");
          }}
        >
          {register ? "Entrar" : "Criar conta"}
        </button>
      </p>
      <p className="auth-privacy">
        <Icon name="Lock" size={12} /> Sua sessão é protegida por cookie
        HttpOnly.
      </p>
    </Modal>
  );
}
