import { build } from "esbuild";
import { mkdir, readFile, writeFile } from "node:fs/promises";
import { dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const project = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const outputDirectory = resolve(project, "standalone");
const outputFile = resolve(outputDirectory, "nds-granulator-patcher.html");

const result = await build({
  entryPoints: [resolve(project, "standalone/entry.tsx")],
  bundle: true,
  format: "iife",
  platform: "browser",
  target: ["safari15", "chrome100", "firefox100"],
  minify: true,
  write: false,
  jsx: "automatic",
});

const script = result.outputFiles.find(file => file.path.endsWith(".js")) ?? result.outputFiles[0];
if (!script) throw new Error("The standalone JavaScript bundle was not produced.");

const sourceCss = await readFile(resolve(project, "app/globals.css"), "utf8");
const css = sourceCss.replace(/^@import\s+["']tailwindcss["'];?\s*/m, "");
const safeScript = script.text.replace(/<\/script/gi, "<\\/script");

const html = `<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="color-scheme" content="dark">
  <title>Ambient Granulator for NDS — Standalone Patcher</title>
  <style>${css}</style>
</head>
<body>
  <div id="root"></div>
  <script>${safeScript}</script>
</body>
</html>
`;

await mkdir(outputDirectory, { recursive: true });
await writeFile(outputFile, html);
console.log(outputFile);
