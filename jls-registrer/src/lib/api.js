import {
  RegistryClient,
  RegistryError,
} from "../../shared/registry-client.mjs";
export { RegistryError as ApiError };
const client = new RegistryClient();
export function request(path, options = {}) {
  const method = options.method || "GET";
  return client.request(path, {
    ...options,
    ...(!["GET", "HEAD"].includes(method) &&
    /^\/(settings|apis|libs|libraries|deployments)(\/|$)/.test(path)
      ? { idempotencyKey: crypto.randomUUID() }
      : {}),
  });
}
export function formatDate(value) {
  return new Intl.DateTimeFormat("pt-BR", {
    dateStyle: "short",
    timeStyle: "short",
  }).format(new Date(value));
}
export async function copyText(value) {
  if (!navigator.clipboard)
    throw new Error(
      "A cópia requer HTTPS ou localhost. Selecione e copie o texto.",
    );
  await navigator.clipboard.writeText(value);
}
