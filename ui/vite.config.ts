import react from "@vitejs/plugin-react";
import { defineConfig } from "vite";
import { viteSingleFile } from "vite-plugin-singlefile";

// One self-contained file, so the target can serve it with no other assets.
export default defineConfig({
  plugins: [react(), viteSingleFile()],
  server: { proxy: { "/events": "http://127.0.0.1:8080" } },
});
