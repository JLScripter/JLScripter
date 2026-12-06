export const API_PREFIX = "/api/v1";
export const REGISTRY_VERSION = "0.2.0";
export const CLI_VERSION = "0.2.0";
export const CAPABILITIES = Object.freeze({
  runtime: false,
  encryption: false,
  sharing: false,
  multiFile: false,
  realtime: true,
});
export const COMMANDS = Object.freeze([
  {
    syntax: "jlsr",
    description:
      "Abrir a tela inicial interativa (jls-registry é equivalente).",
  },
  {
    syntax: "jlsr login [google|github|facebook]",
    description: "Autorizar este dispositivo no navegador.",
  },
  { syntax: "jlsr whoami", description: "Consultar a conta e sessão atuais." },
  {
    syntax: "jlsr ls",
    description: "Listar projetos pelo estado atual do backend.",
  },
  {
    syntax: "jlsr send arquivo.jls --api",
    description: "Criar um projeto ou nova versão de API.",
  },
  {
    syntax: "jlsr send arquivo.jls --lib --version 1.0.0 --description TEXTO",
    description: "Publicar uma versão imutável de biblioteca.",
  },
  {
    syntax: "jlsr <nome> --api status|check|port|enable|disable|delete",
    description: "Consultar ou alterar o mesmo projeto usado pelo site.",
  },
  {
    syntax: "jlsr <nome> --api start|stop|restart",
    description: "Operações de runtime; exigem runner real configurado.",
  },
  {
    syntax: "jlsr <nome> --lib status|check|delete",
    description: "Consultar integridade ou arquivar uma biblioteca.",
  },
  {
    syntax: "jlsr setting",
    description: "Consultar configurações e sua revisão no backend.",
  },
  {
    syntax:
      "jlsr setting --language pt-BR|en-US --visibility PRIVATE|PUBLIC|UNLISTED",
    description: "Atualizar configurações com controle de concorrência.",
  },
  {
    syntax: "jlsr security",
    description: "Consultar dispositivos e vencimento das chaves.",
  },
  { syntax: "jlsr logout", description: "Revogar somente esta conexão." },
  {
    syntax: "jlsr login g|gh|f",
    description: "Atalhos Google, GitHub e Facebook. Exigem OAuth configurado.",
  },
  {
    syntax: "jlsr list / jlsr -l",
    description: "Aliases de jlsr ls; projetos consultados no backend.",
  },
  {
    syntax: "jlsr <nome> --api logs [--live]",
    description: "Logs de runtime; indisponíveis sem runner configurado.",
  },
  {
    syntax: "jlsr <nome> --api setting",
    description: "Configurações individuais do projeto; gravação usa revisão.",
  },
  {
    syntax: "jlsr <nome> --api share",
    description:
      "Compartilhamento; indisponível enquanto não houver ACL no backend.",
  },
  {
    syntax: "jlsr <nome> --lib logs [--live]",
    description: "Eventos reais de publicação e alterações da biblioteca.",
  },
  {
    syntax: "jlsr <nome> --lib setting",
    description: "Configurar descrição e consultar versões da biblioteca.",
  },
  {
    syntax: "jlsr <nome> --lib share",
    description: "Compartilhamento administrativo; depende de ACL no backend.",
  },
  {
    syntax: "jlsr decrypt <nome> --api",
    description:
      "Solicitar descriptografia autorizada; indisponível sem criptografia de artefatos.",
  },
  {
    syntax: "jlsr decrypt <nome> --lib",
    description:
      "Solicitar descriptografia autorizada; nunca gera cópia fictícia.",
  },
  {
    syntax: "jlsr <nome> --api restore / jlsr <nome> --lib restore",
    description: "Restaurar projeto arquivado, preservando o histórico.",
  },
  {
    syntax: "jlsr cache",
    description:
      "Ver uso do cache público local; nunca contém sessão ou estado privado.",
  },
  {
    syntax: "jlsr cache clear [--yes]",
    description:
      "Limpar apenas arquivos gerenciados do cache. Preserva projetos e credenciais.",
  },
  {
    syntax: "jlsr update / jlsr -up",
    description:
      "Consultar a versão informada pelo backend; instalação depende de canal de releases.",
  },
  {
    syntax: "jlsr --version / jlsr -v",
    description:
      "Ver versão da CLI e, em terminal interativo, consultar o runtime instalado.",
  },
  {
    syntax: "jlsr help [api|lib|send]",
    description: "Ajuda geral ou específica, disponível sem login.",
  },
]);
export const API_STATES = Object.freeze([
  "READY",
  "STOPPED",
  "DISABLED",
  "DELETED",
]);
export const STATE_LABELS = Object.freeze({
  READY: "Pronta para hospedagem",
  STOPPED: "Parada",
  DISABLED: "Desativada",
  DELETED: "Arquivada",
  PUBLISHED: "Publicada",
  DEPRECATED: "Descontinuada",
});
export const ALIASES = Object.freeze({ me: "/session", libs: "/libraries" });
