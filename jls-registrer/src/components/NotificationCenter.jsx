import { useMemo, useState } from "react";
import { Badge, Button, Icon } from "./ui";
import { formatDate } from "../lib/api";

const STORAGE = "jls-registrer:notifications:v1";
const PRIVACY = "jls-registrer:privacy:v2";

function readPersisted() {
  try {
    return JSON.parse(localStorage.getItem(STORAGE)) || { read: [] };
  } catch {
    return { read: [] };
  }
}

function canPersist() {
  try {
    return Boolean(JSON.parse(localStorage.getItem(PRIVACY))?.notifications);
  } catch {
    return false;
  }
}

export default function NotificationCenter({ events = [], open, onToggle, onActivity }) {
  const [filter, setFilter] = useState("all");
  const [read, setRead] = useState(() => new Set(readPersisted().read || []));

  function persist(next) {
    setRead(next);
    if (!canPersist()) return;
    try {
      localStorage.setItem(STORAGE, JSON.stringify({ read: [...next] }));
    } catch {}
  }

  const normalized = useMemo(
    () =>
      events.map((event, index) => ({
        ...event,
        _key: String(event.id ?? `${event.created ?? "event"}-${index}`),
      })),
    [events],
  );
  const unread = normalized.filter((event) => !read.has(event._key));
  const visible = (filter === "unread" ? unread : normalized).slice(0, 10);

  function mark(key) {
    const next = new Set(read);
    next.add(key);
    persist(next);
  }

  function markAll() {
    persist(new Set(normalized.map((event) => event._key)));
  }

  return (
    <div className="notification-wrap">
      <button
        className={`icon-button notification-trigger ${open ? "selected" : ""}`}
        title="Notificações"
        aria-label={`${unread.length} notificações não lidas`}
        aria-expanded={open}
        onClick={onToggle}
      >
        <Icon name="Bell" size={18} />
        {unread.length > 0 && (
          <span className="notification-count">
            {unread.length > 9 ? "9+" : unread.length}
          </span>
        )}
      </button>

      {open && (
        <section className="notification-panel advanced" aria-label="Central de notificações">
          <div className="notification-head">
            <div>
              <span className="eyebrow">CENTRAL</span>
              <strong>Notificações</strong>
            </div>
            {unread.length > 0 && (
              <button className="text-button" onClick={markAll}>
                <Icon name="Check" size={13} /> Marcar todas como lidas
              </button>
            )}
          </div>

          <div className="notification-filters">
            <button className={filter === "all" ? "active" : ""} onClick={() => setFilter("all")}>
              Todas <span>{normalized.length}</span>
            </button>
            <button className={filter === "unread" ? "active" : ""} onClick={() => setFilter("unread")}>
              Não lidas <span>{unread.length}</span>
            </button>
          </div>

          <div className="notification-list">
            {visible.length ? (
              visible.map((event) => {
                const isUnread = !read.has(event._key);
                return (
                  <button
                    key={event._key}
                    className={`notification-item ${isUnread ? "unread" : ""}`}
                    onClick={() => mark(event._key)}
                  >
                    <span className="notification-item-icon">
                      <Icon name={isUnread ? "Bell" : "Check"} size={14} />
                    </span>
                    <span>
                      <strong>{event.message || "Atualização no workspace"}</strong>
                      <small>{event.created ? formatDate(event.created) : "Agora"}</small>
                    </span>
                    {isUnread && <i aria-label="Não lida" />}
                  </button>
                );
              })
            ) : (
              <div className="notification-empty">
                <Icon name="Bell" size={22} />
                <strong>{filter === "unread" ? "Tudo lido." : "Nada novo por aqui."}</strong>
                <p>Publicações, conexões e alterações aparecerão aqui.</p>
              </div>
            )}
          </div>

          <div className="notification-footer">
            <Badge tone={unread.length ? "amber" : "green"}>
              {unread.length ? `${unread.length} pendente(s)` : "Em dia"}
            </Badge>
            <Button
              variant="ghost"
              onClick={() => {
                onActivity();
                onToggle(false);
              }}
            >
              Ver atividade <Icon name="ArrowRight" size={13} />
            </Button>
          </div>
        </section>
      )}
    </div>
  );
}
