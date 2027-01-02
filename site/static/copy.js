// Adds a button to each code block that copies its text.
document.querySelectorAll(".code").forEach((figure) => {
  if (!navigator.clipboard) return;
  const button = document.createElement("button");
  button.className = "copy";
  button.type = "button";
  button.textContent = "Copy";
  button.addEventListener("click", async () => {
    await navigator.clipboard.writeText(figure.querySelector("pre").textContent);
    button.textContent = "Copied";
    setTimeout(() => (button.textContent = "Copy"), 1500);
  });
  figure.append(button);
});

// Color theme switcher: "light", "dark", or "system" (follows prefers-color-scheme).
const themeButtons = document.querySelectorAll("[data-theme-set]");
const readTheme = () => {
  try {
    const saved = localStorage.getItem("theme");
    return saved === "light" || saved === "dark" ? saved : "system";
  } catch {
    return "system";
  }
};
const applyTheme = (mode) => {
  if (mode === "light" || mode === "dark") document.documentElement.dataset.theme = mode;
  else delete document.documentElement.dataset.theme;
  themeButtons.forEach((btn) => btn.setAttribute("aria-pressed", String(btn.dataset.themeSet === mode)));
};
if (themeButtons.length) {
  applyTheme(readTheme());
  themeButtons.forEach((btn) => {
    btn.addEventListener("click", () => {
      const mode = btn.dataset.themeSet;
      try {
        if (mode === "light" || mode === "dark") localStorage.setItem("theme", mode);
        else localStorage.removeItem("theme");
      } catch {
        // Storage can be blocked in strict privacy modes; still apply for this page view.
      }
      applyTheme(mode);
    });
  });
  window.addEventListener("storage", (event) => {
    if (event.key === "theme") applyTheme(readTheme());
  });
}

// Home page collapsible directory filter.
const dirFilter = document.getElementById("dir-filter");
if (dirFilter) {
  const groups = Array.from(document.querySelectorAll("[data-dir-group]"));
  dirFilter.addEventListener("input", () => {
    const q = dirFilter.value.trim().toLowerCase();
    for (const group of groups) {
      let visible = 0;
      for (const item of group.querySelectorAll("[data-page-item]")) {
        const match = !q || item.textContent.toLowerCase().includes(q);
        item.hidden = !match;
        if (match) visible++;
      }
      group.hidden = visible === 0;
    }
  });
}
