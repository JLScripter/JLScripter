import { useEffect, useState, useRef } from "react";
import { STATE_LABELS, REGISTRY_VERSION } from "../shared/contract.mjs";
import Overview from "./pages/Overview";
import LibraryDetail from "./pages/LibraryDetail";
import Docs from "./pages/Documentation";
import { request, formatDate } from "./lib/api";
import {
  Badge,
  Button,
  CodeBlock,
  CopyButton,
  EmptyState,
  Icon,
  Modal,
  PageHeading,
} from "./components/ui";
import LibraryCard from "./components/LibraryCard";
import AuthModal from "./components/AuthModal";
import CookieConsent from "./components/CookieConsent";
import NotificationCenter from "./components/NotificationCenter";
import ProfilePage from "./pages/Profile";
import {
  ProjectModal,
  PublishModal,
  SettingsPage,
  TerminalPage,
} from "./pages/Workspace";

const navigation = [
  ["overview", "LayoutDashboard", "Visão geral"],
  ["libraries", "Package", "Bibliotecas"],
  ["apis", "Globe", "Minhas APIs"],
  ["activity", "Activity", "Atividade"],
];
const secondary = [
  ["profile", "User", "Perfil"],
  ["terminal", "Terminal", "Conectar terminal"],
  ["settings", "Settings", "Configurações"],
];
const titles = {
  overview: "Visão geral",
  libraries: "Bibliotecas",
  apis: "Minhas APIs",
  activity: "Atividade",
  terminal: "Terminal",
  profile: "Perfil",
  settings: "Configurações",
  docs: "Documentação",
  connect: "Autorizar terminal",
};
const currentRoute = () =>
  location.pathname === "/connect"
    ? "connect"
    : location.pathname === "/docs/registry"
      ? "docs"
      : location.hash.slice(1) || "overview";
const blankAccount = { libraries: [], deployments: [], tokens: [], events: [] };
export default function App() {
  const [route, setRoute] = useState(currentRoute),
    [libraries, setLibraries] = useState([]),
    [backend, setBackend] = useState(false),
    [health, setHealth] = useState({ providers: [] }),
    [session, setSession] = useState({ user: null, csrf: null }),
    [account, setAccount] = useState(blankAccount);
  const [auth, setAuth] = useState(false),
    [registerRequested, setRegisterRequested] = useState(false),
    [pendingRegistration, setPendingRegistration] = useState(null),
    [selected, setSelected] = useState(null),
    [query, setQuery] = useState(""),
    [filter, setFilter] = useState("Todas"),
    [sort, setSort] = useState("featured"),
    [modal, setModal] = useState(null),
    [notice, setNotice] = useState(""),
    [sidebar, setSidebar] = useState(false),
    [notifications, setNotifications] = useState(false),
    [cookies, setCookies] = useState(false);
  const [catalogPage, setCatalogPage] = useState({
    total: 0,
    nextOffset: null,
  });
  const [realtime, setRealtime] = useState(false);
  const refreshSequence = useRef(0),
    refreshRef = useRef(null),
    filtersRef = useRef(null);
  filtersRef.current = {
    q: query,
    category: filter === "Todas" ? "" : filter,
    sort,
  };
  const [uiPrefs, setUiPrefs] = useState(() => {
    const defaults = {
      theme: "dark",
      effects: "subtle",
      density: "comfortable",
      motion: "full",
      glow: true,
      sidebarCollapsed: false,
    };
    try {
      const consent =
        JSON.parse(localStorage.getItem("jls-registrer:privacy:v2")) ||
        JSON.parse(localStorage.getItem("jls-registrer:privacy:v1"));
      if (!consent?.preferences) return defaults;
      return {
        ...defaults,
        ...(JSON.parse(localStorage.getItem("jls-registrer:ui:v2")) || {}),
      };
    } catch {
      return defaults;
    }
  });
  async function refresh() {
    const sequence = ++refreshSequence.current;
    try {
      const [h, s, list] = await Promise.all([
        request("/health"),
        request("/session"),
        request(
          "/libraries?" +
            new URLSearchParams({ ...filtersRef.current, limit: "40" }),
        ),
      ]);
      if (
        h.service !== "JLS Registrer" ||
        !Array.isArray(list.libraries) ||
        !("user" in s)
      ) {
        throw new Error("Backend incompatível com o contrato do registro.");
      }
      const data = s.user ? await request("/account") : blankAccount;
      if (sequence !== refreshSequence.current) return;
      setBackend(true);
      setHealth(h);
      setSession(s);
      const visibleLibraries = list.libraries.filter((library) => library.official !== true);
      setLibraries(visibleLibraries);
      setCatalogPage({
        ...list.pagination,
        total: visibleLibraries.length,
      });
      setAccount(data);
      if (s.registrationRequired) {
        const registration = await request("/auth/registration");
        if (sequence !== refreshSequence.current) return;
        setPendingRegistration(registration);
        setAuth(true);
      }
      setSelected((previous) =>
        previous?.official === false
          ? list.libraries.find((l) => l.id === previous.id) || null
          : previous,
      );
    } catch (error) {
      if (sequence !== refreshSequence.current) return;
      setBackend(false);
      setHealth({ providers: [], connectionError: error.message });
      setRealtime(false);
      setAccount(blankAccount);
      setSession({ user: null, csrf: null });
    }
  }
  refreshRef.current = refresh;
  useEffect(() => {
    const timer = setTimeout(() => refreshRef.current(), 200);
    return () => clearTimeout(timer);
  }, [query, filter, sort]);
  useEffect(() => {
    const focus = () => refreshRef.current();
    window.addEventListener("focus", focus);
    return () => window.removeEventListener("focus", focus);
  }, []);
  useEffect(() => {
    if (!backend || !session.user) return;
    const events = new EventSource("/api/v1/events/stream");
    let timer;
    const update = () => {
      clearTimeout(timer);
      timer = setTimeout(() => refreshRef.current(), 100);
    };
    events.addEventListener("ready", () => {
      setRealtime(true);
      update();
    });
    events.addEventListener("registry.changed", update);
    events.addEventListener("session.revoked", () => {
      events.close();
      setRealtime(false);
      update();
    });
    events.onerror = () => setRealtime(false);
    return () => {
      clearTimeout(timer);
      events.close();
      setRealtime(false);
    };
  }, [backend, session.user?.id]);
  useEffect(() => {
    refresh();
    const handler = () => {
      setRoute(currentRoute());
      setSelected(null);
      setSidebar(false);
      window.scrollTo(0, 0);
    };
    window.addEventListener("hashchange", handler);
    const error = new URLSearchParams(location.search).get("auth_error");
    if (new URLSearchParams(location.search).get("register") === "1") {
      setRegisterRequested(true);
      setAuth(true);
      history.replaceState(null, "", location.pathname + location.hash);
    }
    if (new URLSearchParams(location.search).get("registration") === "required")
      request("/auth/registration")
        .then((value) => {
          setPendingRegistration(value);
          setAuth(true);
        })
        .catch((error) => setNotice(error.message));
    if (error) {
      setNotice(error);
      history.replaceState(null, "", location.pathname + location.hash);
    }
    return () => window.removeEventListener("hashchange", handler);
  }, []);
  useEffect(() => {
    let theme = uiPrefs.theme;
    if (theme === "system") {
      theme = window.matchMedia?.("(prefers-color-scheme: light)").matches
        ? "light"
        : "dark";
    }
    document.documentElement.dataset.theme = theme;
    document.documentElement.dataset.motion = uiPrefs.motion;
    document.documentElement.dataset.effects = uiPrefs.effects;
    document.documentElement.dataset.density = uiPrefs.density;
    document.documentElement.dataset.glow = uiPrefs.glow ? "on" : "off";
    try {
      const consent =
        JSON.parse(localStorage.getItem("jls-registrer:privacy:v2")) ||
        JSON.parse(localStorage.getItem("jls-registrer:privacy:v1"));
      if (consent?.preferences)
        localStorage.setItem("jls-registrer:ui:v2", JSON.stringify(uiPrefs));
    } catch {}
  }, [uiPrefs]);
  useEffect(() => {
    const key = (e) => {
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "k") {
        e.preventDefault();
        setModal("search");
      }
    };
    window.addEventListener("keydown", key);
    return () => window.removeEventListener("keydown", key);
  }, []);
  useEffect(() => {
    if (!notice) return;
    const timer = setTimeout(() => setNotice(""), 7000);
    return () => clearTimeout(timer);
  }, [notice]);
  function go(page) {
    if (location.pathname === "/connect") {
      history.replaceState(null, "", `/#${page}`);
      setRoute(page);
    } else location.hash = page;
    setSelected(null);
    setSidebar(false);
  }
  function needAuth(action) {
    if (!session.user) {
      setAuth(true);
      return;
    }
    action();
  }
  async function mutate(path, method = "POST", data) {
    const result = await request(path, { method, data, csrf: session.csrf });
    await refresh();
    return result;
  }
  const cli = `jlsr login --server ${backend ? location.origin : "http://127.0.0.1:5178"}\njlsr send minha-lib.jls --lib --version 1.0.0 --description "Minha biblioteca JLScript"\njlsr send api.jls --api --name minha-api\njlsr minha-api --api check\njlsr ls`;
  const filtered = libraries
    .filter(
      (p) =>
        (filter === "Todas" || p.category === filter) &&
        `${p.name} ${p.description} ${p.tags?.join(" ")}`
          .toLowerCase()
          .includes(query.toLowerCase()),
    )
    .sort((a, b) =>
      sort === "name"
        ? a.name.localeCompare(b.name)
        : sort === "recent"
          ? (b.created || "").localeCompare(a.created || "")
          : 0,
    );
  const categories = [
    "Todas",
    ...new Set(libraries.map((p) => p.category).filter(Boolean)),
  ];
  const viewLibrary = (id) => {
    setSelected(libraries.find((p) => p.id === id));
    setModal(null);
    window.scrollTo(0, 0);
  };
  const guardButton = (label, action, icon = "Plus") => (
    <Button icon={icon} variant="primary" onClick={() => needAuth(action)}>
      {label}
    </Button>
  );
  return (
    <div className={`app-shell ${uiPrefs.sidebarCollapsed ? "sidebar-collapsed" : ""}`}>
      {sidebar && (
        <button
          className="sidebar-scrim"
          aria-label="Fechar navegação"
          onClick={() => setSidebar(false)}
        />
      )}
      <aside className={`sidebar ${sidebar ? "is-open" : ""} ${uiPrefs.sidebarCollapsed ? "is-collapsed" : ""}`}>
        <a
          href="#overview"
          className="brand"
          onClick={(e) => {
            e.preventDefault();
            go("overview");
          }}
        >
          <span className="brand-mark">
            JL
            <span />
          </span>
          <span>
            JLS Registrer<small>CODE. CONNECT. CREATE.</small>
          </span>
        </a>
        <button
          className="sidebar-collapse"
          aria-label={uiPrefs.sidebarCollapsed ? "Expandir sidebar" : "Recolher sidebar"}
          title={uiPrefs.sidebarCollapsed ? "Expandir sidebar" : "Recolher sidebar"}
          onClick={() =>
            setUiPrefs((old) => ({
              ...old,
              sidebarCollapsed: !old.sidebarCollapsed,
            }))
          }
        >
          <Icon name={uiPrefs.sidebarCollapsed ? "ChevronRight" : "ArrowLeft"} size={15} />
          <span>{uiPrefs.sidebarCollapsed ? "Abrir" : "Recolher"}</span>
        </button>
        <button
          className="workspace-selector"
          onClick={() => needAuth(() => go("profile"))}
        >
          <span className="workspace-avatar">
            {session.user?.name?.slice(0, 1).toUpperCase() || "J"}
          </span>
          <span>
            <strong>{session.user?.name || "Meu workspace"}</strong>
            <small>
              {session.user
                ? "Conta pessoal"
                : "Seu próximo projeto começa aqui"}
            </small>
          </span>
          <Icon name="ChevronDown" size={14} />
        </button>
        <span className="nav-label">WORKSPACE</span>
        <nav aria-label="Navegação principal">
          {navigation.map(([id, icon, label]) => (
            <button
              key={id}
              className={`nav-item ${route === id && !selected ? "active" : ""}`}
              onClick={() => go(id)}
            >
              <Icon name={icon} />
              {label}
              {id === "libraries" && (
                <span className="nav-count">{libraries.length}</span>
              )}
              {id === "apis" && account.deployments.length > 0 && (
                <span className="nav-count">{account.deployments.length}</span>
              )}
            </button>
          ))}
        </nav>
        <span className="nav-label tools-label">FERRAMENTAS</span>
        <nav aria-label="Ferramentas">
          {secondary.map(([id, icon, label]) => (
            <button
              key={id}
              className={`nav-item ${route === id && !selected ? "active" : ""}`}
              onClick={() => go(id)}
            >
              <Icon name={icon} />
              {label}
            </button>
          ))}
          <button
            className={`nav-item ${route === "docs" ? "active" : ""}`}
            onClick={() => go("docs")}
          >
            <Icon name="BookOpen" />
            Documentação
            <Icon name="ArrowUpRight" size={14} className="nav-end" />
          </button>
        </nav>
        <div className="sidebar-bottom">
          <div className="terminal-promo">
            <span className="mini-label">
              <Icon name="Terminal" size={14} />
              DO LOCAL PARA O MUNDO
            </span>
            <strong>Seu código merece ir além.</strong>
            <p>Conecte seu terminal e publique sua primeira biblioteca.</p>
            <button onClick={() => go("terminal")}>
              Vamos começar <Icon name="ArrowRight" size={14} />
            </button>
          </div>
          <button
            className="sidebar-status"
            onClick={() => {
              refresh();
              setNotice("Verificando a conexão com o backend…");
            }}
          >
            <span className={`status-dot ${backend ? "green" : "amber"}`} />
            {backend ? (health.hosting === "cloudflare-workers" ? "Registry online" : "Backend local conectado") : "Backend indisponível"}
            <span>v{REGISTRY_VERSION}</span>
          </button>
          <button
            className="user-profile"
            onClick={() => (session.user ? go("profile") : setAuth(true))}
          >
            <span className="profile-avatar">
              <Icon name="User" size={16} />
            </span>
            <span>
              <strong>{session.user?.name || "Entre no seu workspace"}</strong>
              <small>{session.user?.email || "Crie algo que é seu."}</small>
            </span>
            <Icon name="ChevronRight" size={15} />
          </button>
        </div>
      </aside>
      <div className="main-shell">
        <header className="topbar">
          <div className="breadcrumbs">
            <button
              className="icon-button mobile-menu"
              onClick={() => setSidebar(true)}
              aria-label="Abrir menu"
            >
              <Icon name="Menu" />
            </button>
            <Icon name="Layers" size={15} />
            <span>Workspace</span>
            <span className="crumb-divider">/</span>
            <strong>
              {selected ? selected.name : titles[route] || "Visão geral"}
            </strong>
          </div>
          <div className="topbar-actions">
            <button
              className="global-search"
              aria-label="Buscar bibliotecas (Ctrl K)"
              onClick={() => setModal("search")}
            >
              <Icon name="Search" size={14} />
              <span>Buscar bibliotecas...</span>
              <kbd>Ctrl K</kbd>
            </button>
            <NotificationCenter
              events={account.events}
              open={notifications}
              onToggle={(value) =>
                setNotifications((old) =>
                  typeof value === "boolean" ? value : !old,
                )
              }
              onActivity={() => go("activity")}
            />
            <span className="header-separator" />
            {session.user ? (
              <button
                className="avatar-button"
                onClick={() => go("profile")}
                title={session.user.name}
              >
                {session.user.name.slice(0, 1).toUpperCase()}
              </button>
            ) : (
              <Button
                className="header-login"
                onClick={() => setAuth(true)}
                icon="User"
              >
                Entrar
              </Button>
            )}
          </div>
        </header>
        <main id="main-content" className="content" key={selected?.id || route}>
          {session.user && (
            <p className="form-note" role="status">
              <span className={`status-dot ${realtime ? "green" : "amber"}`} />
              {realtime
                ? "Sincronizado com o terminal"
                : "Reconectando sincronização; atualize para confirmar o estado."}
            </p>
          )}
          {selected ? (
            <LibraryDetail
              library={selected}
              back={() => setSelected(null)}
              go={go}
            />
          ) : route === "overview" ? (
            <Overview
              libraries={libraries}
              catalogTotal={catalogPage.total}
              account={account}
              session={session}
              go={go}
              viewLibrary={viewLibrary}
            />
          ) : route === "libraries" ? (
            <>
              <PageHeading
                eyebrow="ECOSSISTEMA JLSCRIPT"
                title="Encontre sua próxima possibilidade."
                description="Bibliotecas publicadas no Registry. Se ninguém adicionou, a lista fica vazia — como deveria."
                action={guardButton(
                  "Publicar biblioteca",
                  () => setModal("publish"),
                  "Upload",
                )}
              />
              <div className="catalog-toolbar">
                <label className="catalog-search">
                  <Icon name="Search" size={17} />
                  <input
                    value={query}
                    onChange={(e) => setQuery(e.target.value)}
                    placeholder="Buscar por nome, recurso ou palavra-chave"
                    aria-label="Buscar bibliotecas"
                  />
                  {query && (
                    <button
                      className="icon-button"
                      aria-label="Limpar busca"
                      onClick={() => setQuery("")}
                    >
                      <Icon name="X" size={14} />
                    </button>
                  )}
                </label>
                <select
                  aria-label="Ordenar bibliotecas"
                  value={sort}
                  onChange={(e) => setSort(e.target.value)}
                >
                  <option value="featured">Em destaque</option>
                  <option value="name">Nome: A–Z</option>
                  <option value="recent">Publicações recentes</option>
                </select>
              </div>
              <div className="filter-tabs">
                {categories.map((c) => (
                  <button
                    key={c}
                    className={filter === c ? "active" : ""}
                    onClick={() => setFilter(c)}
                  >
                    {c}
                    {c === "Todas" && <span>{catalogPage.total}</span>}
                  </button>
                ))}
              </div>
              <div className="results-label">
                {catalogPage.total}{" "}
                {filtered.length === 1
                  ? "biblioteca encontrada"
                  : "bibliotecas encontradas"}
                <span>
                  <Icon name="Package" size={13} />
                  Somente publicações reais do Registry
                </span>
              </div>
              {backend && catalogPage.nextOffset !== null && (
                <Button
                  onClick={async () => {
                    const sequence = refreshSequence.current;
                    try {
                      const list = await request(
                        "/libraries?" +
                          new URLSearchParams({
                            ...filtersRef.current,
                            offset: String(catalogPage.nextOffset),
                            limit: "40",
                          }),
                      );
                      if (sequence !== refreshSequence.current) return;
                      const visibleLibraries = list.libraries.filter(
                        (library) => library.official !== true,
                      );
                      setLibraries((old) => {
                        const merged = [
                          ...new Map(
                            [...old, ...visibleLibraries].map((l) => [l.id, l]),
                          ).values(),
                        ];
                        setCatalogPage({ ...list.pagination, total: merged.length });
                        return merged;
                      });
                    } catch (e) {
                      setNotice(e.message);
                    }
                  }}
                >
                  Carregar mais bibliotecas
                </Button>
              )}
              <div className="library-grid">
                {filtered.map((l) => (
                  <LibraryCard library={l} key={l.id} onOpen={viewLibrary} />
                ))}
              </div>
              {!filtered.length && (
                <EmptyState
                  icon="Search"
                  title="Nenhuma biblioteca por aqui."
                  description="Tente outro termo ou escolha uma categoria diferente."
                  action={
                    <Button
                      onClick={() => {
                        setQuery("");
                        setFilter("Todas");
                      }}
                    >
                      Limpar filtros
                    </Button>
                  }
                />
              )}
            </>
          ) : route === "apis" ? (
            <>
              <PageHeading
                eyebrow="SEU CÓDIGO, ALÉM DO LOCAL"
                title="Minhas APIs"
                description="Guarde seus projetos e prepare o próximo deploy."
                action={guardButton("Novo projeto de API", () =>
                  setModal("project"),
                )}
              />
              <div className="info-callout">
                <Icon name="Server" />
                <div>
                  <strong>Um código salvo ainda não é uma API no ar.</strong>
                  <p>
                    A hospedagem 24h precisa de servidor e runner isolado. Por
                    enquanto, seus arquivos ficam salvos como rascunhos; nenhum
                    código enviado é executado pelo site.
                  </p>
                </div>
                <Badge tone="amber">Infraestrutura pendente</Badge>
              </div>
              {account.deployments.length ? (
                <div className="project-list">
                  {account.deployments.map((d) => (
                    <article key={d.id} className="project-card">
                      <span className="module-icon blue">
                        <Icon name="Globe" size={23} />
                      </span>
                      <div>
                        <h3>{d.name}</h3>
                        <p>
                          {d.entry} · Criado em {formatDate(d.created)}
                        </p>
                      </div>
                      <Badge tone="amber">
                        {STATE_LABELS[d.status] || d.status}
                      </Badge>
                      <Button
                        onClick={async () => {
                          try {
                            await mutate(`/apis/${d.id}/start`);
                          } catch (e) {
                            setNotice(e.message);
                          }
                        }}
                      >
                        Iniciar
                      </Button>
                      <Button
                        onClick={async () => {
                          try {
                            await mutate(
                              `/apis/${d.id}/${d.status === "DISABLED" ? "enable" : "disable"}`,
                              "POST",
                              { revision: d.revision },
                            );
                          } catch (e) {
                            setNotice(e.message);
                          }
                        }}
                      >
                        {d.status === "DISABLED" ? "Habilitar" : "Desativar"}
                      </Button>
                      <button
                        className="icon-button"
                        aria-label={`Excluir ${d.name}`}
                        onClick={() => setModal({ type: "delete", project: d })}
                      >
                        <Icon name="Trash2" size={16} />
                      </button>
                    </article>
                  ))}
                </div>
              ) : (
                <EmptyState
                  icon="Globe"
                  title="Toda grande API começa com uma ideia."
                  description="Salve seu arquivo .jls aqui. Quando houver infraestrutura, ele poderá evoluir de rascunho para aplicação hospedada."
                  action={guardButton("Adicionar minha primeira API", () =>
                    setModal("project"),
                  )}
                />
              )}
              <section className="guide-card">
                <span className="mini-label">COMECE NO TERMINAL</span>
                <h3>Primeiro rode localmente. Depois, compartilhe.</h3>
                <CodeBlock
                  code={
                    "jls run api.jls\n\n# Salve o projeto no registro\njls-reg deploy api.jls --name minha-api"
                  }
                  filename="terminal"
                />
              </section>
            </>
          ) : route === "activity" ? (
            <>
              <PageHeading
                eyebrow="ACOMPANHE SEU WORKSPACE"
                title="Cada passo, no seu lugar."
                description="Publicações, conexões e alterações feitas por você."
              />
              {account.events.length ? (
                <div className="activity-list">
                  {account.events.map((e) => (
                    <article key={e.id}>
                      <span className="activity-point">
                        <Icon name="Check" size={14} />
                      </span>
                      <div>
                        <strong>{e.message}</strong>
                        <time>{formatDate(e.created)}</time>
                      </div>
                      <Badge tone="subtle">Workspace</Badge>
                    </article>
                  ))}
                </div>
              ) : (
                <EmptyState
                  icon="Activity"
                  title="Uma página em branco. Por enquanto."
                  description="Quando você publicar uma biblioteca ou conectar um terminal, seus eventos reais aparecerão aqui."
                  action={
                    <Button
                      onClick={() =>
                        session.user ? go("terminal") : setAuth(true)
                      }
                    >
                      {session.user
                        ? "Conectar terminal"
                        : "Entrar para começar"}
                    </Button>
                  }
                />
              )}
            </>
          ) : route === "terminal" || route === "connect" ? (
            <TerminalPage
              user={session.user}
              isConnect={route === "connect"}
              cli={cli}
              signIn={() => setAuth(true)}
              mutate={mutate}
              notify={setNotice}
              backend={backend}
            />
          ) : route === "profile" ? (
            <ProfilePage
              session={session}
              account={account}
              health={health}
              mutate={mutate}
              setSession={setSession}
              signIn={() => setAuth(true)}
              notify={setNotice}
              logout={async () => {
                try {
                  if (health.authentication?.mode === "managed") {
                    location.assign("/signout-with-chatgpt?return_to=%2F");
                    return;
                  }
                  await mutate("/auth/logout");
                  setNotice("Você saiu da sua conta.");
                  go("overview");
                } catch (e) {
                  setNotice(e.message);
                }
              }}
            />
          ) : route === "settings" ? (
            <SettingsPage
              session={session}
              account={account}
              mutate={mutate}
              signIn={() => setAuth(true)}
              notify={setNotice}
              privacy={() => setCookies(true)}
              uiPrefs={uiPrefs}
              setUiPrefs={setUiPrefs}
            />
          ) : (
            <Docs go={go} />
          )}
          <footer className="page-footer">
            <span>
              <span className="mini-jl">JL</span>Feito para quem constrói em
              JLScript.
            </span>
            <div>
              <button onClick={() => go("docs")}>Documentação</button>
              <button onClick={() => setCookies(true)}>Privacidade</button>
              <span>JLS Registrer © 2026</span>
            </div>
          </footer>
        </main>
      </div>
      {auth && (
        <AuthModal
          providers={health.providers}
          authentication={health.authentication}
          initialRegister={registerRequested}
          pending={pendingRegistration}
          backend={backend}
          onClose={() => {
            setAuth(false);
            setRegisterRequested(false);
          }}
          onSuccess={async (s) => {
            setSession(s);
            setAuth(false);
            setRegisterRequested(false);
            setPendingRegistration(null);
            if (s.returnTo?.startsWith("/connect?")) {
              location.assign(s.returnTo);
              return;
            }
            await refresh();
            setNotice("Bem-vindo ao seu workspace.");
          }}
        />
      )}
      {modal === "publish" && (
        <PublishModal
          onClose={() => setModal(null)}
          mutate={mutate}
          onSuccess={() => {
            setModal(null);
            setNotice(
              "Biblioteca publicada. A versão e o código já estão no registro.",
            );
            go("libraries");
          }}
        />
      )}
      {modal === "project" && (
        <ProjectModal
          onClose={() => setModal(null)}
          mutate={mutate}
          onSuccess={() => {
            setModal(null);
            setNotice("Rascunho salvo. Nenhum processo foi iniciado.");
            go("apis");
          }}
        />
      )}
      {modal?.type === "delete" && (
        <Modal
          title="Arquivar este projeto?"
          subtitle={`${modal.project.name} sairá da lista ativa. O histórico será preservado e poderá ser restaurado pelo terminal com restore.`}
          onClose={() => setModal(null)}
        >
          <div className="form-actions">
            <Button onClick={() => setModal(null)}>Cancelar</Button>
            <Button
              variant="danger"
              onClick={async () => {
                try {
                  await mutate(`/apis/${modal.project.id}`, "DELETE");
                  setModal(null);
                  setNotice("Projeto arquivado. Histórico preservado.");
                } catch (e) {
                  setNotice(e.message);
                }
              }}
            >
              Remover rascunho
            </Button>
          </div>
        </Modal>
      )}
      {modal === "search" && (
        <Modal
          title="Sua próxima descoberta."
          subtitle="Busque no catálogo de bibliotecas."
          onClose={() => setModal(null)}
          wide
        >
          <label className="catalog-search">
            <Icon name="Search" />
            <input
              autoFocus
              value={query}
              onChange={(e) => setQuery(e.target.value)}
              placeholder="API, áudio, arquivos..."
            />
          </label>
          <div className="search-results">
            {libraries
              .filter((l) =>
                `${l.name} ${l.description}`
                  .toLowerCase()
                  .includes(query.toLowerCase()),
              )
              .slice(0, 6)
              .map((l) => (
                <button key={l.id} onClick={() => viewLibrary(l.id)}>
                  <span className={`module-icon ${l.color}`}>
                    <Icon name={l.icon} />
                  </span>
                  <span>
                    <strong>{l.name}</strong>
                    <small>{l.description}</small>
                  </span>
                  <Icon name="ArrowUpRight" size={16} />
                </button>
              ))}
          </div>
        </Modal>
      )}
      {notice && (
        <div role="status" className="toast">
          <Icon name="Bell" size={17} />
          <span>{notice}</span>
          <button
            className="icon-button"
            onClick={() => setNotice("")}
            aria-label="Fechar aviso"
          >
            <Icon name="X" size={15} />
          </button>
        </div>
      )}
      <CookieConsent forceOpen={cookies} onDismiss={() => setCookies(false)} />
    </div>
  );
}
