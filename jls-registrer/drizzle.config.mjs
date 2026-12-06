import { defineConfig } from "drizzle-kit";

export default defineConfig({
  dialect: "sqlite",
  schema: "./server/cloud/schema.mjs",
  out: "./drizzle",
});
