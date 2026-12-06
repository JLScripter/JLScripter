/* Markdown seguro e leve: sem CDN, sem HTML bruto e sem executar conteúdo do modelo. */
(function (root) {
  "use strict";
  function escapeHTML(s) {
    return String(s).replace(
      /[&<>"']/g,
      (c) =>
        ({
          "&": "&amp;",
          "<": "&lt;",
          ">": "&gt;",
          '"': "&quot;",
          "'": "&#39;",
        })[c],
    );
  }
  function inline(source) {
    // Remove code spans before typography and hyperlinks, preventing accidental interpretation.
    const saved = [];
    let s = String(source).replace(/`([^`\n]+)`/g, (_, v) => {
      const id = saved.length;
      saved.push("<code>" + escapeHTML(v) + "</code>");
      return "\u0001" + id + "\u0002";
    });
    s = escapeHTML(s);
    s = s.replace(
      /\[([^\]\n]{1,250})\]\((https?:\/\/[^\s)"'<>]{1,1500})\)/gi,
      (_, label, url) => {
        const urlText = url.replace(/&amp;/g, "&");
        try {
          const parsed = new URL(urlText);
          if (!["http:", "https:"].includes(parsed.protocol)) return label;
          return (
            '<a href="' +
            escapeHTML(parsed.href) +
            '" target="_blank" rel="noopener noreferrer nofollow">' +
            label +
            "</a>"
          );
        } catch {
          return label;
        }
      },
    );
    s = s
      .replace(/\*\*([^*\n]+)\*\*/g, "<strong>$1</strong>")
      .replace(/__([^_\n]+)__/g, "<strong>$1</strong>")
      .replace(/~~([^~\n]+)~~/g, "<del>$1</del>")
      .replace(/(^|[^*])\*([^*\n]+)\*(?!\*)/g, "$1<em>$2</em>");
    return s.replace(/\u0001(\d+)\u0002/g, (_, i) => saved[Number(i)] || "");
  }
  function block(lines) {
    if (!lines.length) return "";
    const first = lines[0];
    if (
      /^\s*[-*+]\s+/.test(first) &&
      lines.every((l) => /^\s*[-*+]\s+/.test(l))
    )
      return (
        "<ul>" +
        lines
          .map((l) => "<li>" + inline(l.replace(/^\s*[-*+]\s+/, "")) + "</li>")
          .join("") +
        "</ul>"
      );
    if (
      /^\s*\d+[.)]\s+/.test(first) &&
      lines.every((l) => /^\s*\d+[.)]\s+/.test(l))
    )
      return (
        "<ol>" +
        lines
          .map(
            (l) => "<li>" + inline(l.replace(/^\s*\d+[.)]\s+/, "")) + "</li>",
          )
          .join("") +
        "</ol>"
      );
    if (lines.every((l) => /^\s*>\s?/.test(l)))
      return (
        "<blockquote>" +
        lines
          .map((l) => "<p>" + inline(l.replace(/^\s*>\s?/, "")) + "</p>")
          .join("") +
        "</blockquote>"
      );
    return "<p>" + lines.map(inline).join("<br>") + "</p>";
  }
  function tableToHTML(lines) {
    const cells = (l) =>
      l
        .trim()
        .replace(/^\||\|$/g, "")
        .split("|")
        .map((c) => c.trim());
    const head = cells(lines[0]);
    const rows = lines.slice(2);
    if (head.length < 2 || head.length > 12 || rows.length > 100) return null;
    const row = (arr, tag) =>
      "<tr>" +
      arr
        .slice(0, head.length)
        .map((c) => "<" + tag + ">" + inline(c) + "</" + tag + ">")
        .join("") +
      "</tr>";
    return (
      '<div class="table-scroll"><table><thead>' +
      row(head, "th") +
      "</thead><tbody>" +
      rows.map((l) => row(cells(l), "td")).join("") +
      "</tbody></table></div>"
    );
  }
  function render(markdown) {
    const lines = String(markdown || "")
      .replace(/\r\n?/g, "\n")
      .split("\n");
    const out = [];
    let bucket = [];
    let code = null;
    let language = "";
    function flush() {
      if (bucket.length) {
        out.push(block(bucket));
        bucket = [];
      }
    }
    function putCode() {
      const text = code.join("\n");
      let lang =
        language.replace(/[^a-zA-Z0-9_+#.-]/g, "").slice(0, 32) || "código";
      out.push(
        '<div class="code-wrap"><div class="code-head"><span class="language">' +
          escapeHTML(lang) +
          '</span><button type="button" class="copy-code" title="Copiar código">Copiar código</button></div><pre><code>' +
          escapeHTML(text) +
          "</code></pre></div>",
      );
      code = null;
      language = "";
    }
    for (let i = 0; i < lines.length; i++) {
      const l = lines[i];
      const match = l.match(/^\s{0,3}```\s*([^`]*)\s*$/);
      if (code !== null) {
        if (match) {
          putCode();
        } else code.push(l);
        continue;
      }
      if (match) {
        flush();
        code = [];
        language = match[1];
        continue;
      }
      if (!l.trim()) {
        flush();
        continue;
      }
      const heading = l.match(/^\s{0,3}(#{1,4})\s+(.+)$/);
      if (heading) {
        flush();
        let level = Math.min(4, heading[1].length);
        out.push("<h" + level + ">" + inline(heading[2]) + "</h" + level + ">");
        continue;
      }
      if (/^\s*(---+|\*\*\*+)\s*$/.test(l)) {
        flush();
        out.push("<hr>");
        continue;
      }
      if (
        i + 1 < lines.length &&
        /\|/.test(l) &&
        /^\s*\|?[\s:\-|]+\|[\s:\-|]*$/.test(lines[i + 1])
      ) {
        flush();
        let j = i + 2;
        while (j < lines.length && lines[j].trim() && lines[j].includes("|"))
          j++;
        const html = tableToHTML(lines.slice(i, j));
        if (html) {
          out.push(html);
          i = j - 1;
          continue;
        }
      }
      // Different block styles become independent blocks even without blank lines.
      if (bucket.length) {
        const first = bucket[0];
        const kind = (v) =>
          /^\s*[-*+]\s+/.test(v)
            ? "ul"
            : /^\s*\d+[.)]\s+/.test(v)
              ? "ol"
              : /^\s*>/.test(v)
                ? "quote"
                : "p";
        if (kind(first) !== kind(l)) flush();
      }
      bucket.push(l);
    }
    if (code !== null) putCode();
    flush();
    return out.join("\n");
  }
  root.JLSMarkdown = { render, escapeHTML };
  if (typeof module !== "undefined" && module.exports)
    module.exports = { render, escapeHTML };
})(typeof window !== "undefined" ? window : globalThis);
