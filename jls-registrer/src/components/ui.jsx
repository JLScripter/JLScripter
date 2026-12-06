import { useEffect, useRef, useState } from "react";
import {
  Activity,
  ArrowLeft,
  ArrowRight,
  ArrowUpRight,
  Bell,
  BookOpen,
  Box,
  Braces,
  Check,
  CheckCircle2,
  ChevronDown,
  ChevronRight,
  Code2,
  Command,
  Copy,
  Database,
  ExternalLink,
  FileCode2,
  Filter,
  GitFork as Github,
  Globe,
  Image,
  KeyRound,
  LayoutDashboard,
  Layers,
  Link2,
  Loader2,
  Lock,
  LogOut,
  Mail,
  Menu,
  MoreHorizontal,
  Music2,
  Package,
  Palette,
  PanelsTopLeft,
  Plus,
  Search,
  Server,
  Settings,
  Shield,
  ShieldCheck,
  Sigma,
  Terminal,
  Trash2,
  Upload,
  User,
  X,
} from "lucide-react";
import { copyText } from "../lib/api";
const icons = {
  Activity,
  ArrowLeft,
  ArrowRight,
  ArrowUpRight,
  Bell,
  BookOpen,
  Box,
  Braces,
  Check,
  CheckCircle2,
  ChevronDown,
  ChevronRight,
  Code2,
  Command,
  Copy,
  Database,
  ExternalLink,
  FileCode2,
  Filter,
  Github,
  Globe,
  Image,
  KeyRound,
  LayoutDashboard,
  Layers,
  Link2,
  Loader2,
  Lock,
  LogOut,
  Mail,
  Menu,
  MoreHorizontal,
  Music2,
  Package,
  Palette,
  PanelsTopLeft,
  Plus,
  Search,
  Server,
  Settings,
  Shield,
  ShieldCheck,
  Sigma,
  Terminal,
  Trash2,
  Upload,
  User,
  X,
};
export function Icon({ name, size = 18, ...rest }) {
  const Component = icons[name] || Box;
  return (
    <Component size={size} strokeWidth={1.65} aria-hidden="true" {...rest} />
  );
}
export function Button({
  children,
  icon,
  variant = "secondary",
  className = "",
  ...props
}) {
  return (
    <button className={`button ${variant} ${className}`} {...props}>
      {icon && <Icon name={icon} size={16} />} {children}
    </button>
  );
}
export function Badge({ children, tone = "", dot = false }) {
  return (
    <span className={`badge ${tone}`}>
      {dot && <span className="status-dot" />}
      {children}
    </span>
  );
}
export function CopyButton({ value, label = "Copiar", compact = false }) {
  const [copied, setCopied] = useState(false);
  const [error, setError] = useState("");
  useEffect(() => {
    if (copied) {
      const timer = setTimeout(() => setCopied(false), 1800);
      return () => clearTimeout(timer);
    }
  }, [copied]);
  return (
    <span className="copy-wrap">
      <button
        className={`copy-button ${compact ? "compact" : ""}`}
        title={copied ? "Copiado" : label}
        aria-label={copied ? "Copiado" : label}
        onClick={async () => {
          try {
            await copyText(value);
            setCopied(true);
            setError("");
          } catch (e) {
            setError(e.message);
          }
        }}
      >
        <Icon name={copied ? "Check" : "Copy"} size={15} />
        {!compact && (copied ? "Copiado" : label)}
      </button>
      {error && <small role="alert">{error}</small>}
    </span>
  );
}
export function Modal({ title, subtitle, children, onClose, wide = false }) {
  const ref = useRef();
  const close = useRef(onClose);
  close.current = onClose;
  useEffect(() => {
    const old = document.activeElement;
    const oldOverflow = document.body.style.overflow;
    document.body.style.overflow = "hidden";
    ref.current?.focus();
    const handler = (e) => {
      if (e.key === "Escape") close.current();
      if (e.key === "Tab") {
        const nodes = ref.current?.querySelectorAll(
          'button:not(:disabled),a[href],input,textarea,select,[tabindex="0"]',
        );
        if (!nodes?.length) return;
        const first = nodes[0],
          last = nodes[nodes.length - 1];
        if (e.shiftKey && document.activeElement === first) {
          e.preventDefault();
          last.focus();
        } else if (!e.shiftKey && document.activeElement === last) {
          e.preventDefault();
          first.focus();
        }
      }
    };
    document.addEventListener("keydown", handler);
    return () => {
      document.removeEventListener("keydown", handler);
      document.body.style.overflow = oldOverflow;
      old?.focus?.();
    };
  }, []);
  return (
    <div
      className="modal-backdrop"
      onMouseDown={(e) => {
        if (e.target === e.currentTarget) onClose();
      }}
    >
      <section
        ref={ref}
        className={`modal ${wide ? "wide" : ""}`}
        role="dialog"
        aria-modal="true"
        aria-labelledby="dialog-title"
        tabIndex={-1}
      >
        <button
          className="icon-button modal-close"
          aria-label="Fechar janela"
          onClick={onClose}
        >
          <Icon name="X" />
        </button>
        <div className="modal-mark">
          <Icon name="Layers" size={24} />
        </div>
        <h2 id="dialog-title">{title}</h2>
        {subtitle && <p className="modal-subtitle">{subtitle}</p>}
        {children}
      </section>
    </div>
  );
}
export function EmptyState({ icon = "Package", title, description, action }) {
  return (
    <div className="empty-state">
      <span className="empty-icon">
        <Icon name={icon} size={27} />
      </span>
      <h3>{title}</h3>
      <p>{description}</p>
      {action}
    </div>
  );
}
export function PageHeading({ eyebrow, title, description, action }) {
  return (
    <div className="page-heading">
      <div>
        {eyebrow && <span className="eyebrow">{eyebrow}</span>}
        <h1>{title}</h1>
        {description && <p>{description}</p>}
      </div>
      {action}
    </div>
  );
}
export function CodeBlock({ code, filename = "exemplo.jls" }) {
  return (
    <div className="code-block">
      <div className="code-header">
        <span>
          <Icon name="FileCode2" size={14} />
          {filename}
        </span>
        <CopyButton value={code} compact />
      </div>
      <pre>
        <code>
          {code.split("\n").map((line, i) => (
            <span className="code-line" key={i}>
              <span className="line-number">{i + 1}</span>
              <span>
                {line
                  .split(
                    /("(?:[^"\\]|\\.)*"|\b(?:import|let|va|func|mostrar|show|return|retorne)\b|#\w+)/g,
                  )
                  .map((part, j) => (
                    <span
                      key={j}
                      className={
                        part.startsWith('"')
                          ? "syntax-string"
                          : /^(import|let|va|func|return|retorne)$/.test(part)
                            ? "syntax-keyword"
                            : part.startsWith("#")
                              ? "syntax-module"
                              : ""
                      }
                    >
                      {part}
                    </span>
                  ))}
              </span>
            </span>
          ))}
        </code>
      </pre>
    </div>
  );
}
