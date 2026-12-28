import path from "node:path"
import { defineConfig } from "vite"
import react from "@vitejs/plugin-react"
import tailwindcss from "@tailwindcss/vite"

export default defineConfig({
  plugins: [react(), tailwindcss()],
  resolve: {
    alias: {
      "@": path.resolve(__dirname, "./src"),
    },
  },
  build: {
    manifest: true,
    outDir: "../public",
    emptyOutDir: true,
    rollupOptions: {
      input: "src/main.tsx",
      output: {
        manualChunks(id) {
          if (id.includes("node_modules/react") || id.includes("node_modules/scheduler")) {
            return "vendor-react"
          }
          if (id.includes("node_modules/@radix-ui")) {
            return "vendor-radix"
          }
          if (id.includes("node_modules/@dnd-kit")) {
            return "vendor-dnd"
          }
        },
      },
    },
  },
  server: {
    port: 5173,
    proxy: {
      "^/(login|register|logout|board|issues|uploads|health)": {
        target: "http://127.0.0.1:8080",
        changeOrigin: true,
      },
    },
  },
})
