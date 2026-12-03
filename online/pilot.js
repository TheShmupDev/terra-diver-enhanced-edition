const $ = id => document.getElementById(id);
const statusLine = $("status");
function readInvitation() {
    const params = new URLSearchParams(location.hash.slice(1));
    if (params.has("code")) $("link").elements.code.value = params.get("code");
    if (params.has("name")) $("create").elements.name.value = params.get("name");
    if (/^[0-9a-f]{32}$/.test(params.get("claim") || "")) {
        const form = $("recover");
        form.elements.code.value = params.get("claim");
        form.closest("details").open = true;
        form.querySelector("button").textContent = "Claim pilot with a passkey";
    }
    if (location.hash) history.replaceState(null, "", location.pathname + location.search);
}
readInvitation();
window.addEventListener("hashchange", readInvitation);
async function api(action, data = {}) {
    const response = await fetch("/api/pilot/" + action, {
        method: "POST", headers: {"Content-Type": "application/json"}, body: JSON.stringify(data)
    });
    if (!response.ok) throw Error(await response.text());
    return response.json();
}
async function refresh(message = "") {
    const me = await api("me");
    $("signin").hidden = Boolean(me.name);
    $("account").hidden = !me.name;
    $("pilot-name").textContent = me.name || "";
    $("back").hidden = !me.name || location.search !== "?return=share";
    statusLine.textContent = message;
    $("devices").replaceChildren();
    if (!me.name) { $("score-history").removeAttribute("href"); return; }
    $("score-history").href = "/pilots/" + me.id;
    for (const device of me.devices) {
        const item = document.createElement("li");
        item.append(device.label + " · linked " + new Date(device.linked * 1000).toLocaleString() + " ");
        const button = document.createElement("button");
        button.textContent = "Unlink";
        button.onclick = () => act(button, async () => { await api("revoke", {id:device.id}); await refresh("Device unlinked."); });
        item.append(button);
        $("devices").append(item);
    }
    if (!me.devices.length) $("devices").textContent = "No launchers linked yet.";
}
async function act(button, operation) {
    button.disabled = true;
    try { await operation(); }
    catch (error) { statusLine.textContent = error.name === "NotAllowedError" ? "Passkey request cancelled or timed out. Try again." : error.message; }
    finally { button.disabled = false; }
}
function decode(s) {
    return Uint8Array.from(atob(s.replace(/-/g, "+").replace(/_/g, "/")), c => c.charCodeAt(0));
}
function encode(bytes) {
    return btoa(Array.from(new Uint8Array(bytes), b => String.fromCharCode(b)).join("")).replace(/\+/g,"-").replace(/\//g,"_").replace(/=+$/,"");
}
async function passkey(kind, extra) {
    if (!window.PublicKeyCredential) throw Error("Open this page in a browser that supports passkeys.");
    const options = await api("start", {kind, ...extra});
    options.challenge = decode(options.challenge);
    if (options.user) options.user.id = decode(options.user.id);
    const credential = kind === "login" ? await navigator.credentials.get({publicKey:options})
                                         : await navigator.credentials.create({publicKey:options});
    const response = {};
    for (const field of ["clientDataJSON","attestationObject","authenticatorData","signature","userHandle"])
        if (credential.response[field]) response[field] = encode(credential.response[field]);
    const result = await api("finish", {credential:{id:credential.id, rawId:encode(credential.rawId),
        type:credential.type, response, clientExtensionResults:credential.getClientExtensionResults()}});
    await refresh();
    if (result.recovery) {
        $("backup").hidden = false;
        $("recovery-code").textContent = result.recovery;
    }
}
$("login").onclick = () => act($("login"), () => passkey("login", {}));
for (const id of ["create", "recover", "link", "rename"]) {
    $(id).onsubmit = event => {
        event.preventDefault();
        const values = new FormData(event.currentTarget);
        act(event.submitter, async () => {
            if (id === "create") await passkey(id, {name:values.get("name").trim()});
            if (id === "recover") { await passkey(id, {recovery:values.get("code").trim()}); $("recover").reset(); }
            if (id === "rename") { await api("rename", {name:values.get("name").trim()}); await refresh("Name updated on your scores."); }
            if (id === "link") {
                await api("approve", {code:values.get("code").trim().toUpperCase().replace("-","")});
                $("link").reset();
                await refresh("Launcher linked. You can return to the game.");
            }
        });
    };
}
$("saved").onclick = () => { $("recovery-code").textContent = ""; $("backup").hidden = true; };
$("logout").onclick = () => act($("logout"), async () => { await api("logout"); $("saved").click(); await refresh("Signed out."); });
refresh().catch(error => { statusLine.textContent = error.message; });
