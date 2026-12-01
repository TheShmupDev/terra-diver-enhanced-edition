# ShmupDev community poll

The Cloudflare Worker replaces the poll on Home and on `/poll`. Other game services pass through to the existing site. The ballot and “Just show me results” use the same Managed Turnstile widget. It loads after the visitor chooses an action. A results request displays totals without issuing a voting cookie or changing a ballot.

The SQLite-backed Durable Object owns the public tally. `OPENING_TOTALS` is the one-time snapshot from the previous poll. For a returning browser, the Worker looks up the signed legacy ballot and carries its existing choice forward when changed. New submissions to the former poll do not add to the Cloudflare tally.

## Temporarily turn off the browser check

In Cloudflare, open **Workers & Pages → shmupdev-poll → Settings → Variables and Secrets**. Set the text variable `POLL_BOT_CHECK` to `off` and deploy the change. Set it to `on` to restore protection. Both settings use the same ballots. Suspending the Worker route would display the older poll.

Deploy from this directory with `npx wrangler@4 deploy`. The production site key is public and the matching `TURNSTILE_SECRET` is a Worker secret. The configuration enables checks on redeployment.

## Check the poll locally

Run `npm exec --yes --package=miniflare@5.20261129.0-beta -- sh -c 'NODE_PATH="$(dirname "$(dirname "$(command -v miniflare)")")" node test.cjs'` in this directory. The checks use a temporary ballot box and simulated verification responses.
