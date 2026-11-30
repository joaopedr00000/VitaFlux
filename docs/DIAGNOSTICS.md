# Network diagnostics 01.02

Discovery uses https://api.fluxer.app/.well-known/fluxer and the public API address in its response. CA bundle initialized before HTTPS, strict hostname/certificate verification retained. Credential requests accepted only on fluxer.com or api.fluxer.app over port 443; redirects with credentials remain forbidden.

Logs: ux0:data/VitaFlux/log.txt and log_prev.txt. Only allowlisted diagnostic messages and numeric status fields; no tokens, handoff codes, message contents or response bodies. The file is capped near 64 KiB and rotated at next start. Send log.txt after reproducing a failure.
