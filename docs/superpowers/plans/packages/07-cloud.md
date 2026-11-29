# P07 · Cloudflare relay and cloud database

**Own** cloud/{src,tests,migrations,wrangler.jsonc,package.json}. Use TypeScript Workers, D1 for account-level metadata and one Durable Object per opaque household ID for live routing. House establishes an outbound authenticated WSS connection. LAN operation has no cloud dependency. Cloud-enabled speech/inference is a separate future opt-in with its own data and provider review.

| Store | Records | Owner and expiry |
|---|---|---|
| D1 | households(id), guardians(external_subject, household_id, role), house_keys(key_id, public_key, revoked_at), pairing challenges(hash, expires_at, used_at) | Worker migrations. Single-use claims, authorization recheck on each command, indexed expiry and revocation. Only pseudonymous control metadata. |
| Durable Object SQLite | command_id, household/device identifier, requested status, expires_at, acknowledgement; reconnect cursor | One household per object. Set a short command TTL (proposed 30 s), retain terminal receipts 24 h for deduplication/status, then prune. Retain identifiers as needed for replay rejection through TTL. |
| House SQLite | Profiles, medical notes, nicknames, facts, recordings, credentials and command application record | P02 is authoritative. These records have no cloud mirror in v1. Cloud logs include opaque trace IDs, status and latency only. |

### 1. Enroll house and parent

- [ ] Use a configured OIDC provider for guardian authentication. Bind a short-lived single-use challenge to the intended guardian and household through a local paired session. A house proves possession of its enrolled key. Validate token issuer, audience, expiry, household membership and key revocation before connection and command dispatch.
- [ ] Implement /remote/v1/state and POST /remote/v1/commands for scoped status/pause. Authenticate household selection server-side. Bridge commands to house → toy; require applied acknowledgement to travel back. House rechecks command expiry and current local permission. Presence alone never implies applied.
- [ ] On reconnect discard expired commands, deduplicate deliveries and return current state. Support unlink and credential rotation. Test duplicate claims, household mismatch, revoked keys, expiry during outage and delayed ACK.
- [ ] Run npm --prefix cloud test using the Workers Vitest integration and local bindings. Demonstrate the relay with two independent synthetic households. Inspect D1 contents and logs for disallowed fields.

### 2. Promote the optional service

- [ ] Use separate local, staging and production D1 IDs, Durable Object namespaces, secrets and route configuration. Use Wrangler local dev with local bindings for repeatable CI, then run a staging smoke for real TLS, outbound sockets, hibernation/reconnect and rotation.
- [ ] Apply additive D1 migrations before deploying the dependent Worker. Version Durable Object classes/storage migrations separately. Roll back Worker code only to a revision compatible with the migrated schema. Revoke one test house and confirm its established path can no longer issue or receive authorized commands.
- [ ] Return a staging deployment guide, configuration example with placeholders, cleanup procedure and troubleshooting for house offline vs relay unavailable. [Local development](https://developers.cloudflare.com/workers/local-development/) · [Durable Object WebSockets](https://developers.cloudflare.com/durable-objects/best-practices/websockets/) · [D1 migrations](https://developers.cloudflare.com/d1/reference/migrations/)
