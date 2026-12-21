// Interface colour (Settings → Robot): a per-browser choice, like the
// language. Loaded in each page's <head> so the colour is right from the
// first paint. Orange is the default and the project's colour.
const Theme = (() => {
  const STORAGE_KEY = 'cwc.accent';
  const COLORS = ['orange', 'blue', 'green', 'purple', 'pink', 'teal'];

  function preference() {
    try {
      const value = localStorage.getItem(STORAGE_KEY);
      return COLORS.includes(value) ? value : 'orange';
    } catch {
      return 'orange';
    }
  }

  function apply() {
    const color = preference();
    if (color === 'orange') document.documentElement.removeAttribute('data-accent');
    else document.documentElement.dataset.accent = color;
  }

  function setPreference(color) {
    try {
      if (color === 'orange') localStorage.removeItem(STORAGE_KEY);
      else localStorage.setItem(STORAGE_KEY, color);
    } catch {
      // Private browsing: the choice lasts until the page is reloaded.
    }
    if (color === 'orange') document.documentElement.removeAttribute('data-accent');
    else document.documentElement.dataset.accent = color;
  }

  apply();
  return { COLORS, preference, setPreference };
})();
