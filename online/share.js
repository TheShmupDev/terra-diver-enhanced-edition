const output = document.querySelector("output");
const upload = document.querySelector("#upload");
let accountName = "", accountId = "";
if (upload) {
    const label = document.querySelector("#pilot-label");
    const update = () => {
        const ranked = upload.elements.ranked.checked;
        label.hidden = !ranked;
        upload.elements.score.disabled = !ranked;
        document.querySelector("#score-label").hidden = !ranked;
        upload.querySelector('button[type="submit"]').disabled = ranked && !accountName;
    };
    upload.elements.ranked.addEventListener("change", update);
    fetch("/api/pilot/me", {method:"POST", headers:{"Content-Type":"application/json"}, body:"{}"})
        .then(response => response.json()).then(data => {
            accountName = data.name || "";
            accountId = data.id || "";
            if (accountName) label.textContent = "Playing as " + accountName;
            else {
                const link = document.createElement("a");
                link.href = "/pilot?return=share";
                link.textContent = "Sign in or create a pilot to submit your score";
                label.append(link);
            }
            update();
        }).catch(() => { label.textContent = "Pilot service unavailable. Try again shortly."; });
    update();
}
upload?.addEventListener("submit", async event => {
    event.preventDefault();
    const form = event.currentTarget;
    const button = form.querySelector('button[type="submit"]');
    button.disabled = true;
    output.textContent = "Uploading replay…";
    try {
        const file = form.elements.tape.files[0];
        const headers = {"X-Terra-Account":"1", "Content-Type": "application/octet-stream", "X-Terra-Pilot": form.elements.ranked.checked ? accountName : ""};
        if (form.elements.ranked.checked) headers["X-Terra-Owner"] = accountId;
        if (form.elements.ranked.checked && form.elements.score.value)
            headers["X-Terra-Reported-Score"] = String(form.elements.score.valueAsNumber);
        const result = await fetch("/api/replays", {method: "POST", body: file, headers});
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
const forgetPilot = document.querySelector("#forget-pilot");
if (forgetPilot) {
    forgetPilot.hidden = false;
    forgetPilot.addEventListener("click", () => {
        try {
            localStorage.removeItem("terra-pilot");
            output.textContent = "The saved pilot name has been cleared for this site.";
        } catch {
            output.textContent = "Your browser blocked storage access. You can clear this site’s data in your browser settings.";
        }
    });
}
