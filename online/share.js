const output = document.querySelector("output");
document.querySelector("#upload")?.addEventListener("submit", async event => {
    event.preventDefault();
    const form = event.currentTarget;
    const button = form.querySelector("button");
    button.disabled = true;
    output.textContent = "Uploading replay…";
    try {
        const file = form.elements.tape.files[0];
        const result = await fetch("/api/replays", {method: "POST", body: file,
            headers: {"Content-Type": "application/octet-stream", "X-Terra-Pilot": form.elements.pilot.value.trim()}});
        const id = await result.text();
        if (!result.ok || !/^[a-f0-9]{32}$/.test(id)) throw Error(result.status === 429 ? "Too many uploads. Try again shortly." : id.slice(0, 180));
        location.assign("/r/" + id);
    } catch (error) {
        output.textContent = error.message || "Upload failed. Please try again.";
        button.disabled = false;
    }
});
document.querySelector("#copy")?.addEventListener("click", async () => {
    try { await navigator.clipboard.writeText(location.origin + location.pathname); output.textContent = "Link copied."; }
    catch { output.textContent = location.origin + location.pathname; }
});
