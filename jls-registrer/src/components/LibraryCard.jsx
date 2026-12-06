import { Icon, Badge } from "./ui";
export default function LibraryCard({ library, onOpen }) {
  return (
    <button className="library-card" onClick={() => onOpen(library.id)}>
      <div className="library-card-top">
        <span className={`module-icon ${library.color || "mint"}`}>
          <Icon name={library.icon || "Package"} size={22} />
        </span>
        <Badge>v{library.version}</Badge>
      </div>
      <h3>
        {library.name}
        {library.official !== false && <Icon name="CheckCircle2" size={14} />}
      </h3>
      <p>{library.description}</p>
      <div className="library-card-bottom">
        <span>{library.category || "Comunidade"}</span>
        <span>
          {library.official === false ? "Comunidade" : "JLScript"}
          <Icon name="ArrowUpRight" size={12} />
        </span>
      </div>
    </button>
  );
}
