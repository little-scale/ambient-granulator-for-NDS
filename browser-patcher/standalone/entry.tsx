import React from "react";
import { createRoot } from "react-dom/client";
import Home from "../app/page";

const root = document.getElementById("root");

if (!root) throw new Error("Standalone patcher root element is missing.");

createRoot(root).render(
  <React.StrictMode>
    <Home />
  </React.StrictMode>,
);
