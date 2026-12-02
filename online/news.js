// Old home links pointed to rankings and features before games had their own pages.
if (location.hash === "#features" || location.hash === "#rankings") {
    location.replace("/games/terra-diver-enhanced-edition" + location.search + location.hash);
}
