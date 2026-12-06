import { useState } from "react";
import { Badge, Button, Icon, Modal } from "./ui";

const STORAGE = "jls-registrer:privacy:v2";
const LEGACY_STORAGE = "jls-registrer:privacy:v1";
const UI_STORAGE = "jls-registrer:ui:v2";
const NOTIFICATION_STORAGE = "jls-registrer:notifications:v1";

function readChoice() {
  try {
    const current = JSON.parse(localStorage.getItem(STORAGE));
    if (current) return current;
    const legacy = JSON.parse(localStorage.getItem(LEGACY_STORAGE));
    if (legacy) {
      return {
        essential: true,
        preferences: Boolean(legacy.preferences),
        notifications: Boolean(legacy.preferences),
        updatedAt: legacy.updatedAt,
      };
    }
  } catch {}
  return null;
}

export default function CookieConsent({ forceOpen, onDismiss }) {
  const [choice, setChoice] = useState(readChoice);
  const [details, setDetails] = useState(Boolean(forceOpen));
  const [draft, setDraft] = useState(() => ({
    preferences: choice?.preferences ?? true,
    notifications: choice?.notifications ?? true,
  }));

  function save(next) {
    const value = {
      essential: true,
      preferences: Boolean(next.preferences),
      notifications: Boolean(next.notifications),
      updatedAt: new Date().toISOString(),
    };
    try {
      localStorage.setItem(STORAGE, JSON.stringify(value));
      localStorage.removeItem(LEGACY_STORAGE);
      if (!value.preferences) {
        localStorage.removeItem(UI_STORAGE);
        localStorage.removeItem("jls-registrer:motion");
      }
      if (!value.notifications) localStorage.removeItem(NOTIFICATION_STORAGE);
    } catch {}
    setChoice(value);
    setDraft({
      preferences: value.preferences,
      notifications: value.notifications,
    });
    setDetails(false);
    window.dispatchEvent(new CustomEvent("jls:privacy-change", { detail: value }));
    onDismiss?.();
  }

  if (choice && !forceOpen && !details) return null;

  return (
    <>
      {!details && !forceOpen && (
        <aside className="cookie-banner" aria-label="Preferências de cookies">
          <span className="cookie-icon">
            <Icon name="ShieldCheck" size={23} />
          </span>
          <div>
            <strong>Cookies sem pegadinha.</strong>
            <p>
              O login usa cookies essenciais. Tema, efeitos e estado local do
              painel só são salvos se você permitir preferências.
            </p>
            <button className="text-button" onClick={() => setDetails(true)}>
              Personalizar <Icon name="ArrowUpRight" size={12} />
            </button>
          </div>
          <div className="cookie-actions">
            <Button
              onClick={() => save({ preferences: false, notifications: false })}
            >
              Só essenciais
            </Button>
            <Button
              variant="primary"
              onClick={() => save({ preferences: true, notifications: true })}
            >
              Aceitar preferências
            </Button>
          </div>
        </aside>
      )}

      {(details || forceOpen) && (
        <Modal
          title="Cookies e privacidade"
          subtitle="Você pode mudar essas escolhas quando quiser em Configurações."
          onClose={() => {
            setDetails(false);
            onDismiss?.();
          }}
        >
          <div className="cookie-preference-list">
            <div className="preference-row">
              <div>
                <strong>Essenciais</strong>
                <p>
                  Sessão de login, segurança e proteção contra requisições
                  indevidas.
                </p>
              </div>
              <Badge tone="green">Sempre ativos</Badge>
            </div>

            <div className="preference-row">
              <div>
                <strong>Preferências visuais</strong>
                <p>
                  Salva tema, efeitos, densidade e estado recolhido da sidebar
                  neste navegador.
                </p>
              </div>
              <button
                className={`toggle ${draft.preferences ? "on" : ""}`}
                role="switch"
                aria-checked={draft.preferences}
                aria-label="Permitir preferências visuais"
                onClick={() =>
                  setDraft((old) => ({ ...old, preferences: !old.preferences }))
                }
              >
                <span />
              </button>
            </div>

            <div className="preference-row">
              <div>
                <strong>Notificações locais</strong>
                <p>
                  Guarda somente quais avisos você já leu. Não envia push e não
                  cria rastreamento externo.
                </p>
              </div>
              <button
                className={`toggle ${draft.notifications ? "on" : ""}`}
                role="switch"
                aria-checked={draft.notifications}
                aria-label="Permitir estado local de notificações"
                onClick={() =>
                  setDraft((old) => ({
                    ...old,
                    notifications: !old.notifications,
                  }))
                }
              >
                <span />
              </button>
            </div>
          </div>

          <p className="form-note">
            Não há cookies de publicidade ou analytics nesta interface.
          </p>
          <div className="form-actions">
            <Button
              onClick={() => save({ preferences: false, notifications: false })}
            >
              Manter só essenciais
            </Button>
            <Button variant="primary" onClick={() => save(draft)}>
              Salvar escolhas
            </Button>
          </div>
        </Modal>
      )}
    </>
  );
}
