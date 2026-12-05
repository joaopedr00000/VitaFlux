# VitaFlux — recovery and acceptance ledger, post-build 161

Owner authorized experimental compilation on 2026-12-04. No official release or merge authorized. Baseline: b71892414a5b687fd16c88e1af9e866a9a77ba25, successful CI run 47333565004 (build 161). Upstream ThePurpleChat 139b944e8c1fb3dc4858e7a259fa11a06a8ff845. New work is isolated on feature/context-ui-0141. No request is considered implemented merely by being recorded here. Keep source patches, tests and logs versioned; do not discard requirements on CI failure. Latest owner decisions supersede earlier wording: long press opens actions; simple tap opens/navigates; double tap likes; both server screenshots are compact -> More options -> expanded; no external translation, omit Translate; Chat in voice preview means text chat of that exact voice channel without joining; tap reply preview navigates to exact original. Complete all 45 planned UI locale variants before official release, subject to official locale verification. 

## Recovery procedure
Checkout exact desired commit, not a moving branch. Use .github/workflows/build.yml with pinned upstream and scripts/prepare-ui-0131.py, scripts/prepare-port.py, scripts/prepare-vault.py; pinned dependency fetch and VitaSDK image vitasdk/vitasdk:2026.08. Run host tests before target build. Keep CI run URL, head SHA, artifact SHA256 and failure log. Retry same run or correct in a new commit; never remove a feature to make CI pass without owner approval. CI artifacts only, no release. Dependency tags and runner packages may change; not a guarantee of byte-identical output. Preserve baseline and prior PRs. 

## Acceptance ledger
### Snapshot of issue #2
## Prioridade: assistir transmissões de outros participantes
- Em chamadas privadas, de grupo e canais de voz, distinguir compartilhamento de tela de webcam e disponibilizar uma ação explícita para assistir.
- Manter conversa de voz durante a reprodução; reproduzir áudio da transmissão quando publicado, com controle independente.
- Aproveitar a recepção LiveKit existente (`src/native_voice.c`, `src/native_video.c`, `src/video_selection.h`); atualmente o caminho de vídeo aceita H.264 apenas, solicita 360p30 e seleciona uma faixa por vez. Verificar os codecs efetivamente publicados pelo Fluxer; testar H.264 e avaliar VP8/VP9 conforme necessidade e orçamento de CPU/RAM. Não presumir que LiveKit converta codecs automaticamente.
- Priorizar 360p30, com redução adaptativa e avaliar 480p30 se estável; preservar proporções, liberar buffers ao fechar e registrar métricas de codec, quadros, memória e perda de pacotes sem dados sensíveis.
- Corrigir seleção de compartilhamento quando webcam e tela coexistem (a seleção direta atual prioriza câmera); validar início/fim e troca de transmissão, recuperação após perda de pacotes e chamadas com usuários de PC e navegador.
- Critério de aceite: teste no PS Vita físico com transmissão real, imagem e áudio quando disponível, sem interromper a voz nem exceder memória. Nenhuma publicação de tela do próprio Vita (fora do escopo).

## Ajuste de interface futuro (não implementar agora)
- Toque/seleção da própria foto ou nome abre diretamente Editar perfil.
- Engrenagem abre Configurações da conta.
- Preservar navegação por toque e controle físico.

## Restrição desta etapa
Somente planejamento e investigação, sem nova compilação, release ou mudança de executável até autorização. Não reintroduzir funções descartadas anteriormente.

### Snapshot of issue #3
## Navegação contextual com R
- Dentro de um servidor/comunidade (canal de texto ou voz, fora de telas modais), R abre a página de membros daquele servidor, nunca a lista de amigos. Incluir abas Membros (padrão) e Menções do servidor, com contadores de não lidas e navegação para o canal/mensagem ao selecionar uma menção.
- Na área de mensagens privadas/DMs, R abre amigos e notificações pessoais; não misturar a lista de amigos com membros de servidores. R novamente fecha a página; O volta. Preservar os controles específicos de chamadas, vídeo e configurações enquanto suas telas modais estão abertas.
- Ao trocar de servidor, atualizar membros e menções para o servidor selecionado. Respeitar acesso aos canais e estados de leitura; não marcar como lido só por abrir R. Usar dados reais do servidor, sem contadores fictícios.

## Lista de membros fiel ao Fluxer
- Usar nomes originais dos cargos configurados pela comunidade, sem tradução ou categorias inventadas; agrupar conforme a opção de exibir cargo separadamente e a hierarquia real. Um membro não deve ser duplicado em vários grupos; seguir as regras do cliente oficial para cargo exibido e cor efetiva.
- Mostrar cor real do cargo aplicável, contagem por grupo, coroa do proprietário, selo BOT, presença e aparência atenuada de offline; Online/Offline apenas conforme as regras de agrupamento do cliente oficial.
- Preservar acesso ao perfil rápido, rolagem e navegação por toque/controle; renderizar somente linhas visíveis e limitar consultas/cache sem inventar membros ausentes. Validar comunidades com múltiplos cargos, nomes personalizados, bots, membros offline e permissões diferentes.

## Entrega
- Próxima build após a 01.39 experimental. Não cancelar nem alterar a compilação/publicação 01.39 atualmente em andamento. Esta issue registra o requisito; ainda não modifica o código.

### Snapshot of issue #4
## Objetivo
Na tela de login do VitaFlux, exibir um QR Code escaneável que leve diretamente à URL indicada pelo mantenedor:

https://fluxer.com/login?desktop_handoff=1&utm_source

## Comportamento esperado
- Manter o código temporário de desktop handoff exibido no PS Vita, legível ao lado do QR Code, com instruções para escanear pelo celular, autenticar-se no Fluxer oficial e inserir/aprovar o código exibido no console.
- Revisar o QR já documentado na versão 01.28; ajustar o destino existente ou acrescentar o QR caso não esteja presente no fluxo atual. Não duplicar controles desnecessariamente.
- Preservar o handoff atual, a consulta de aprovação, expiração e geração de novo código, cofre e seleção de conta. O QR contém somente a URL pública acima, sem código, token, senha ou identificador pessoal; nunca registrar segredos nos logs.
- Usar a biblioteca QR nativa já existente, contraste alto, margem de silêncio e tamanho adequado à tela 960x544. Manter alternativa de acesso manual à URL.
- Aplicar esta URL apenas ao cliente oficial; builds self-hosted devem manter a origem isolada configurada, sem redirecionar credenciais para o Fluxer oficial.

## Critério de aceite
Escanear com Android e iOS, confirmar a URL indicada, efetuar login e aprovar manualmente o código exibido, verificar que o Vita conclui a sessão e que código expirado pode ser renovado. Validar em console físico.

## Escopo desta etapa
Somente registro no roadmap para implementação futura. Não alterar código, iniciar compilação, cancelar build atual nem publicar release neste momento.

### Snapshot of issue #8
## Owner feedback — VitaFlux 01.41 / build #161
Backlog only. Do not implement, trigger CI, compile, or publish as part of this report. Further hardware feedback is expected.

### 1. Media message deletion
Owner clarification (build #161): tapping the area around media successfully opens the message action menu, but Delete/Excluir is absent. The issue is NOT failure to open the menu. Existing upstream `browser.c` adds ACT_DELETE only for `s_act_own`. Investigate whether ownership is computed correctly for media-only messages, whether deletion permission is evaluated correctly, and whether menu layout clips the delete row. Exact root cause remains unconfirmed.
- [ ] Fix missing Delete/Excluir in the already accessible message action menu for eligible media messages. Preserve existing touch access around media and normal playback.
- [ ] Ensure Delete/Excluir is available for own messages and for other messages only with appropriate server moderation permission, confirmed against API. Confirm destructive action and refresh UI after server success. Do not confuse deleting a message with removing a bookmark or deleting an attachment from local storage.
- [ ] Verify text-only, media-only, mixed and multiple attachments, private/group chats and server channels; test both input methods.

### 2. Toggle bookmark based on saved state
Owner sees only Remove bookmark in message options; expected Add to favorites for unsaved messages and Remove from favorites for saved messages. Static inspection of `scripts/prepare-port.py` around lines 1261–1262 confirms ACT_SAVE and ACT_UNSAVE are currently both appended unconditionally; menu does not consult saved state. `src/social_ui.inc` currently reads saved messages in pages of 12, so a first-page-only check cannot establish absence. The exact reason only Remove is visible requires UI validation (label, menu bounds, touch/controller selection).
- [ ] Determine authoritative bookmark membership for selected message from official API / synchronized events, including later pages, with account-scoped cache and explicit unknown/loading state.
- [ ] Show exactly one action: Add to favorites / Adicionar aos favoritos when unsaved; Remove from favorites / Remover dos favoritos when saved.
- [ ] Update state only after successful official API mutation, reconcile remote changes, handle offline/errors and account switching, avoid extra REST requests per render. Verify documented response statuses.
- [ ] Ensure menu rows, touch targets and controller navigation remain visible on Vita, including media messages.

No other visual issues identified yet by owner; complete hardware test remains pending. Keep current build and other features intact.

### 3. Double-tap to like messages
Owner requests double-tap on a message to react with ❤️ (proposed default). Reuse the official reaction API and existing per-user reaction state; do not create duplicate reactions. Keep the single-tap action menu and media playback behavior intact. Distinguish double-tap from scrolling, avatar/reaction buttons, and media playback; avoid accidental likes. Verify text and media messages, private/group chats and server channels. No code changes or CI until the next planned update.

### 4. Consistent long-press context menus and visual focus
Owner requests long press to open action menus across messages, servers and other contextual items, with a visible focus effect on the pressed target. This supersedes the previous single-tap-to-open-message-menu behavior in section 3. Single tap performs normal navigation/playback/selection; double tap on the message body adds the like reaction; long press opens context actions (suggested threshold 450–500 ms). Highlight the target while holding, dim the surroundings when the context menu opens, and clear focus on cancel, scroll, release outside target, or menu dismissal. Use lightweight native GPU drawing (no full-screen blur or extra framebuffer), preserve touch scrolling and controller shortcuts, and ensure gestures are mutually exclusive. Cover media-only messages, server rail, channels, DMs, profiles and other existing contextual menus. Do not invent actions for items without contextual actions. Verify focus and menu bounds in Vita's 960x544 UI. Backlog only: no source commits, CI or compilation now.

### 5. Contextual menu visual specification (owner screenshot references)
Both server screenshots refer to the SAME server menu, not separate channel/server layouts. This corrects the earlier interpretation.
- Long press server icon: compact focused floating menu, server name, Mark as read, Notification settings, More options. More options opens the expanded server panel.
- Expanded server panel: icon/name, online and total counts if available (never fabricated), grouped rows, subtle separators, monochrome icons; mark read, invite members, community settings, notifications, privacy, community profile, mute, hide muted channels, and existing eligible actions. Permission-gate actions, don't add nonfunctional controls; verify official API before implementing new operations. Back returns to compact menu, dismiss clears focus.
- Message long press: grouped rounded panel with reference-style icons; edit, reply, forward, translate, copy, mark unread, pin/unpin, save/unsave, delete (red), copy message link; only offer actions supported and permitted. Add report where appropriate. Adapt to 960x544, scroll instead of clipping, touch/controller navigation. No expensive blur. Channels/DMs should reuse style; their actual actions depend on context, not the server screenshots.

### 6. Localization audit and future full coverage
Pinned ThePurpleChat i18n.c/h supplies 19 language slots, 48 core vocabulary entries per slot. Its i18n_extra.h has 190 supplemental entries, populated for slots 2–6 and 15–18, missing for slots 7–14 (Indonesian, Filipino, Cebuano, Dutch, Polish, Turkish, Ukrainian, Swedish). English/Portuguese use TR arguments; missing keys fall back to English elsewhere. Static comparison against inherited catalogs found 34/35 distinct literal TR keys missing in social_ui.inc (includes locale tag en-US), 143/165 in prepare-port.py, 26/27 in server_menu.inc, 26/28 in native_video.c. Counts are source scan, not full generated UI coverage, may overlap or include non-display values. No observed runtime verification.
- RELEASE BLOCKER / HIGH PRIORITY (owner decision): complete all 19 existing languages and add the remaining official Fluxer locales before the official release. Audit every generated and native UI text (including errors, reports, calls, menus and pluralization), preserve stable setting indices. Add CI completeness and placeholder compatibility checks. Separate locale IDs from translatable text; map report locale to actual selected language with official fallback. Test font glyph coverage (especially CJK and future RTL), line wrapping, touch targets and truncation on Vita.
- Compare Fluxer API's 44 documented locale codes https://docs.fluxer.com/topics/locales/ (Cebuano is Vita-specific; preserve it). Add the 26 documented locale codes not represented by existing locale slots, including regional variants, before official release (verify mapping against current official locale catalog, preserving Cebuano). Actual official-client coverage may differ from API locale list; validate it. Do not publish the official release until localization completeness and rendering tests pass. Stage RTL/shaping and fonts; do not advertise full coverage before tests.

### 7. Conversation message translation — deferred / not planned with third-party APIs
Owner decision: do not implement translation of conversations or drafts using unofficial external translation services, because of service dependency and reliability. Do not add LibreTranslate, proxy, API keys, backend or external translator integration. Hide/omit Translate from contextual menus unless an official supported Fluxer translation capability becomes available and owner approves it. Interface localization remains independent and is a high-priority release blocker.

No code changes, build or release requested.

### 8. Friend / direct-message context panel (owner screenshots)
Long press a friend's row in the conversation list to open the expanded scrollable DM context panel directly, with focused target, dimmed background, rounded groups, subtle dividers, monochrome icons and destructive actions in red. Header: actual avatar, display name and presence indicator. Match the reference groups:
- Pin/unpin DM conversation; favorite/unfavorite conversation (separate states, labels reflect authoritative state).
- View profile; start voice call (retain existing P2P consent); add/edit note; change/remove friend nickname; delete my messages; close conversation.
- Invite to community (eligible servers only); remove friend; block/unblock.
- Mute/unmute conversation with duration submenu where supported.
- Copy user ID; copy channel ID.
Use official Fluxer API and existing implementations where possible; verify each endpoint, permissions and state, do not ship inert buttons. Delete my messages is potentially irreversible: explicit confirmation, scope only current user's messages in this conversation, official supported deletion mechanism/rate limits, progress/cancel and partial failure handling; do not delete messages belonging to others. Closing a conversation must not delete history or remove friendship. Confirm destructive relationship actions. Preserve simple tap to open DM, scrolling without accidental activation, controller access, all locale strings (release gate), and Vita 960x544 panel scrolling. No external translation services. Backlog only: no source changes, CI or compilation.

### 9. Channel context panel (owner screenshot)
Long press a channel in a server's channel list to open the full scrollable channel context panel directly (not the two-stage server menu). Header: real channel name. Match the reference grouping and order: (1) Mark as read, Add to favorites / Remove from favorites; (2) Copy link; (3) Mute / Unmute channel, Notification settings; (4) Copy channel ID; (5) Delete my messages (red). Use rounded dark groups, subtle dividers, left-aligned consistent icons, focus effect on selected channel, dimmed background, and touch/controller navigation adapted to 960x544. Keep single tap to open channel and scrolling gesture intact. Use official Fluxer API and real synchronized favorite/mute state; verify supported channel types, permissions, notification options and link format. Delete my messages must explicitly confirm scope, delete only the authenticated user's own messages in that channel, honor rate limits, provide progress/cancellation and handle partial failures. No inert controls; validate official API support before exposing actions. Include all locale strings in pre-release localization gate. Backlog only: no source changes, CI or compilation.

### 10. Explicit voice-channel join confirmation (owner screenshot)
A single tap/selection of a voice channel opens a pre-join panel instead of immediately connecting. Follow the provided reference: channel name header, prominent Connect to voice chat button, microphone mute control, deafen/audio control, and Chat button to open the text chat associated with the exact selected voice channel (same channel ID where the official Fluxer API supports text in voice channels). Owner clarification: never open a generic server text channel, DMs, or a different channel. Verify the official channel/chat mapping; if unsupported, indicate unavailability rather than redirecting. Opening Chat must not join the voice channel. Pre-join controls reflect actual pending settings; microphone remains muted by default per existing safety policy. Only an explicit Connect action may initiate network voice join or switch from another active call; preserve existing P2P consent checks. Cancel, back, tap outside, or opening text chat must not join voice or disconnect an existing call. For an already joined channel show current call controls rather than duplicate join; long press still opens channel context actions separately. Adapt to 960x544 touch/controller navigation and all supported languages. Verify accidental tap, scroll, repeated tap, channel switch, reconnect, and no microphone capture before join. Backlog only: no source changes, CI or compilation.

### 11. Message replies, mentions and slowmode layout (owner screenshot IMG_7508)
Match the official mobile reference while adapting to Vita 960x544. Inline mentions are highlighted with tinted rounded background and readable accent/role-aware name; support actual user, role and channel mention resolution as applicable, and do not translate user names or role names. Tapping a mention uses the appropriate existing profile/channel action. Replies display a small curved connector from the main author avatar to a compact preview row above the message, referenced author's small avatar, colored @display name, and a single-line truncated original text or localized media/deleted/unavailable placeholder. Tapping reply preview jumps to the exact referenced message when accessible, with loading/error handling and brief highlight; do not fabricate unavailable text. Keep message author avatar, role color, badges and timestamp aligned as in the reference. Preserve long press action menu, double-tap reaction and scrolling without gesture conflicts. Render only visible rows and reuse cached avatars; avoid per-frame API calls. 
- If actual channel slowmode is active, show localized 'Slow mode enabled' / 'Modo lento ativado' with clock icon just above the composer, as shown. Read official channel rate-limit metadata and update on relevant gateway events; distinguish enabled channel policy from the current user's active cooldown. Display remaining time after a successful send or authoritative rate-limit response; disable or guard send during applicable cooldown, preserve draft, honor exemptions/permissions and server retry-after, and do not apply cooldown to unaffected users. Hide the notice when disabled or not applicable to the channel. Verify channel switches, reconnect, settings updates, long messages, media replies, unresolved mentions, and all supported locales. No translation of conversation contents via third-party services. Backlog only: no source changes, CI or compilation.

## Existing roadmap snapshot
# VitaFlux roadmap

Status: release frozen pending complete background voice and foreground call restoration.

## Next UI milestone — automatic incoming call mode

- [ ] Recognize standard vs P2P incoming DM calls automatically, using authenticated gateway call/voice-state metadata and the existing vf_incoming_p2p consent hint. Correlate the exact call/channel and peer; handle CALL_CREATE, CALL_UPDATE, VOICE_STATE_UPDATE and late/out-of-order updates. Clear stale mode when a call ends. Unknown mode stays unknown until verified; do not infer P2P from a name or silently connect.
- [ ] Show a clear localized "Incoming P2P call" / "Chamada P2P recebida" indicator in the full incoming call screen and compact DM call area, updating if authoritative metadata changes. Standard calls retain normal acceptance.
- [ ] On Accept for P2P, show full-screen risks/benefits before joining: direct media, potentially lower latency, peer IP visibility, current two-person limit, direct-connect failure and standard-call alternative, experimental Vita viewing up to 540p24 (experimental target) (no 4K or free Plutonium claim). Provide Accept P2P and Decline; decline uses actual incoming-call rejection/ignore path, not a standard-call fallback. Preserve microphone-muted default.
- [ ] Add a checkbox "Don't show this warning again" / "Não exibir mais este aviso", unchecked by default, persist only on explicit acceptance in account-local settings, and add a reset/toggle in settings. Suppressing the explanatory dialog must NOT auto-answer calls, bypass gateway grant/peer consent, or join a different call type. The explicit incoming P2P Accept action remains required. No IPs or sensitive signaling in logs.
- [ ] Tests: standard and P2P caller/recipient in both roles, compact/fullscreen, late classification, rejection, call cancellation, reconnect, restart persistence, account isolation, settings reset, warning enabled/disabled, controller/touch and no audio/video regressions. If metadata is incomplete, retain safe consent-required recovery.

## Video milestone — sustained 540p24

- [ ] Run Video Lab 1.0 START quick suite, full X suite, then 30-minute stress on the most promising configuration (current stress mode rotates paths); compare 333/444 MHz with current clock where supported. Collect exact unique reports. Existing lab's 540p output tests target 15 fps for 1080p input; 540p30 source is tested separately. Add a targeted 1080p30 -> 540p30 test before making any performance claim.
- [ ] Rank AVC hardware, planar YUV direct GPU, locally scaled NV12, RGBA fallback, and VPx thread configurations by measured p95/p99 local service latency, throughput, dropped frames, memory, image/color correctness and sustained behavior. Protect call audio and UI responsiveness.
- [ ] Target 960x540 at 24 presented fps (41.67 ms/frame), ideally without mandatory plugins; preserve 540p15 / 480p30 / 360p30 and lower fallbacks. Distinguish received source FPS, decoded FPS, presented FPS and live end-to-end latency.
- [ ] Validate on real calls, including Full HD source, remote webcam, screen sharing, and simultaneous audio/camera. No forced sender resolution changes; no claim of stable 540p24 or higher advertised capability until hardware and real-call validation. Update the P2P notice only after verification.

See [Video Lab](VIDEO_LAB.md) and [previous VP9 experiments](VP9_LAB.md).

### Video Lab 1.1 results and decision
- [x] Offline 1080p30 -> 540p30 paced: NV12 29.07 FPS, direct planar 29.19 FPS, zero decode errors, P95 local latency 24.241 / 6.913 ms at 500 MHz. Short synthetic test, not sustained or live validation. The unpaced planar cases were incomplete (hardware output count), not a valid throughput pass.
- [x] User chose a conservative 540p24 live target. Use the existing validated NV12 mailbox path, deadline-based rate limiter (30->24 without systematic half-rate), sustained adaptation 24->15->10 and recovery. Preserve non-HD lower profiles. Direct mapped YUV remains experimental until cross-thread ownership and long-run visual correctness are verified.
- [ ] Validate live 540p24 (including actual presented FPS, memory, audio, latency and stock clocks). No release until checked.

## Release freeze — mandatory owner approval

No GitHub Release, prerelease, tag-driven publication, updater distribution, or public launch until the owner explicitly approves after all mandatory checks pass. CI artifacts are test builds only. Background voice is a release blocker, not a post-release optional milestone. Existing releases are not changed.

- [ ] Integrate the opt-in ThePurpleChat-derived resident plugin with the native Fluxer audio engine; confirm real incoming/outgoing standard and P2P calls, bidirectional audio, microphone/mute/deafen, stable connection and game audio compatibility.
- [ ] Explicit handoff to background and return to foreground: opening VitaFlux during an active resident call must restore the exact account/channel/peer and open the call UI directly, not login or initiate another call. Allow viewing shared screens and webcams immediately, including 540p24 experimental profile. Preserve consent, mute/deafen, and call identity. Avoid double gateway/RTC/audio ownership; use authenticated local session state, atomic ownership transfer, timeout/rollback, no token on disk, and fail safely. Prefer continuity without audible interruption; if reconnect is unavoidable, measure it and require owner acceptance.
- [ ] Test the round trip repeatedly (VitaFlux → game → VitaFlux → game), including a friend asking to view their screen, long sessions, reconnects, low memory, stopped plugin, app close/reopen, and cleanup. Verify incoming P2P recognition and persistent warning preference as part of the same release gate.
- [ ] Validate real hardware and resolve all reproducible blocking call regressions; "100%" means all agreed acceptance tests pass, not a guarantee against every possible future failure.
- [ ] Owner explicitly approves release after reviewing results. Until then only downloadable CI artifacts; automatic GitHub publishing disabled.

## Shared VitaParty requirement
One installed VitaParty stack maintained in ThePurpleChat; no duplicate VitaFluxPartyBridge or QuickMenuReborn installation. Use existing shared diagnostic ABI and provider-specific audio engines within the shared distribution, with isolated credentials, explicit handoff, single owner, and same-call restoration. Experimental integration: branch experimental/background-voice, commit 53b4245bc162. Release freeze remains mandatory.

### Call UI and share audio follow-up
Single native Accept for incoming calls, P2P label and explicit consent preserved. Separate share volume 0–200% with mute/restore, independent of voice mix. Share audio prefill 60ms, rebuffer rather than advancing RTP cursor on empty queue, per-track playout counters at teardown. Live audio gaps not yet attributed to a measured cause; validate on hardware with 540p24, simultaneous camera and voice. No release.

### Standard call and four-person mesh follow-up
- Prefer H264 payload order in subscriber SDP offer/answer without stripping VP9 or other codecs. Server/publisher ultimately chooses encoding; 540p24 only if H264 negotiated and actual source permits. Keep VP9 360p cap; normal VP9 single worker to reserve audio CPU, validate quality. Standard audio bounded 12-packet queue, 40ms voice/80ms share prefill, recover near live edge, RX priority. Validate physical Vita with normal share and audio counters.
- Overlay: tap blank space to hide immediately, tap again to show; functions only act when visible; retain five-second timeout. 
- Four-person P2P experimental target: 3 authenticated remote peers, isolated per-peer SDP/ICE queues, common Opus capture and mix, one selected video, independent peer join/leave; confirm Fluxer group grant support. Existing one-peer global media and RTC teardown must be refactored before enabling group P2P; no live group support in this build. No release.

### Live VP9 overload / adaptive audio DSP
Build 152 standard stream was VP9 1280x720 despite H264 preference and 144p5 requests: 21 displayed, 17 queue overflows, 876 waiting-key frames, 145–330ms first-frame decode. P2P H264 134 displayed, no drops, ~21ms processed frame; not sustained 24fps. Next build keeps intact queued reference prefix, expands already allocated queue to eight AUs, isolates VP9 on available CPU3 (two-thread fallback), accepts only signaled base temporal layer on oversized normal VP9, reports actual FPS and elapsed viewing duration. A single-layer source cannot be resized before software decode. Adaptive SpeexDSP fixed-point 16kHz / 20ms / 200ms tail replaces experimental echo correlator when initialized; use final mixed speaker output including share, filter before mic gain, denoise -18dB, residual suppression -35/-12dB, no hard noise gate; retain fallback correlation if allocation fails. Validate echo with speakers and mic unmuted, simultaneous speech, headphones, and DSP timing. No physical validation yet; no release.


## Implementation status
All newly requested post-161 UI changes start pending until code commit and tests. Existing experimental functionality inherited unchanged. Hardware validation required for all user-facing changes. Track each increment in PR and CI; do not mark full scope complete until demonstrated.

### Increment 1 — code checkpoint f9f4f40f6c836c4cc35d93c46c872dc3fdb57307
- Bookmark state lookup: implemented paginated official collection query, worker and unknown/retry menu state; one mutually exclusive save/unsave row. Test later pages, errors, account isolation, remote change while menu open. Official docs https://docs.fluxer.com/http-api/users/content/ ; empty page and permission filtering remain server constraints. No runtime tests yet.
- Message menu sizing: widened and bounded row height; dim overlay and target border. Existing owner-delete action preserved; missing delete root cause on hardware not established. Grouped icons/scrolling/full layout and permission-gated moderation actions still pending.
- Touch input: 500ms long press on messages and servers; text-body double tap adds heart if not already present. Media cards retain single tap playback; double tap directly on the media and all channel/DM/profile menus remain pending. Validate gesture conflicts, modal priorities and real console. Focus while holding (before menu) remains pending.
- Server compact -> more options implemented using existing expanded menu and mute/unmute submenu; full reference visual/actions/membership counts and settings parity still pending.
- Existing exact reply jump via around fetch preserved; highlight added. Full curved connector, mention styling, referenced avatar and unavailable-message handling still pending.
- Voice channel prejoin UI added, explicit connect and exact selected channel text chat path, pending mute/deafen selection, no join for Chat. Verify API compatibility, permissions, call identity, reconnect and all entry paths on real Vita. Pending controls should not be considered validated. 
- Remaining scope: complete all UI languages/variants and localization tests, DM/channel expanded menus and their official API operations, slowmode notice/cooldown, full visual parity, other outstanding issue #2/#3/#4, VitaParty and hardware release gates. No third-party translation. No official release.
- CI build result not yet known. The following PR builds only this increment, not every roadmap feature. If any anchor mismatch or compilation error, use the documented baseline, compare incremental commits, fix on branch and rerun; preserve all remaining scope.

### Increment 2 — foreground media reliability and slowmode (2026-12-04)
- Build 162 CI run 47349100859 passed host-tests and vita-build; exact build ID a8ab1fdab0c3. No physical validation yet.
- New commits: 527b00d adds official slowmode endpoint polling and cooldown UI; 9a81b82 adds bounded retry after established P2P transport loss, same consented authenticated peer only; fd76d19 generalizes negotiated RTX to VP8/H264; b449d6a tests RTX mappings; da197e3d defers Opus allocation until packets arrive and clears unused share-audio decoder. New runtime log records VP9 conversion SIMD setting and libvpx version. Build 162 compile log reports 299 defined NEON symbols in libvpx; presence does not prove runtime dispatch or speed. CMake uses -mfpu=neon. VP9 lab reports build config and conversion comparisons.
- Slowmode official API https://docs.fluxer.com/http-api/channels/#get-channel-slowmode-state ; poll every 15 seconds and after send, no per-frame network. Remaining: authoritative send-response cooldown, gateway invalidation, icon and locale coverage. Test bypass, account/channel switching and send errors. No test results claimed for increment 2 yet.
- User explicitly excludes background voice in this increment; keep VitaParty unchanged, release gate still pending unless owner explicitly changes it. Four-person P2P requires independent per-peer RTC, signaling and shared mixing; current transport remains single remote peer. Full locale coverage, DM/channel menus, visual parity and real console validation remain outstanding. No official release.

### Touch hotfix — user hardware report build 4a9116181ed5
Long press did not work on hardware. Uploaded session has no gesture logs, so exact cause unconfirmed. Fix sample failure handling, increase slop to 18px with brief excursion tolerance, use monotonic ms, retry rejected hold and check on release, suppress release tap when menu opens. Add privacy-safe duration/outcome logs and host gesture test. Preserve all existing functionality. Current implemented long press targets remain messages and servers; DM/channel expanded menus remain pending. Hardware test required. No background voice changes.

### Second touch correction — hardware report after #166
CI #166 passed but owner still cannot use long press. No new log supplied, so exact failed route not established. Remove competing idle touch read, debounce brief no-contact samples, avoid converting rejected long holds to normal taps, classify dispatch result (1 message, 2 server, 3 sidebar, 4 friend; negative means rejected). Add initial sidebar and friends context panels with actual open/profile/copy actions only; remaining official actions still pending. Full menu parity not claimed. Keep #166 as previous successful compile. No voice/video changes.

### Third touch diagnostic — logs from #166 and #167
Owner logs 2f0d41f72a71 and 35020a931964 correspond to merge commits of the two prior corrections. Both sessions boot and load history; neither contains any `[touch]` entry. Build #167 CI host and Vita jobs passed. This does not establish whether physical contacts were sampled, released prematurely, or never tested in the recorded interval. New change records home sampling initialization, first sample, five-second aggregate sample/contact/fresh timestamp counts and every contact begin/end, drag and dispatch outcome, without IDs/coordinates/content. The one home reader uses SDK polling when idle and fresh blocking read while contact is active (measure frame pacing), validates original contact ID and rejects multi-touch. Release duration uses first no-contact time rather than debounce completion. No voice/video changes. Test on physical Vita before declaring resolved; request a 1-second hold in message, server and channel followed by the log.

### Root cause confirmed — #168 physical log 68403e76331e
CMakeLists.txt add_executable uses src/main.c, not upstream/src/main.c. Previous three gesture patches targeted dead upstream main; actual active loop still dispatched only tap/drag. This explains absent startup and contact diagnostics. Move hold state, debounce, sampling diagnostics, original finger validation and release suppression directly into src/main.c; remove unused upstream main patch while retaining browser handler and header declaration. Preserve native video/IME paths; add compiled-object validation to CI to prove the active main contains the diagnostic dispatch. #168 compiled successfully but failed hardware. Next build requires actual hardware test; no voice/video changes. No release.

### Build #169 validation failure — run 47374766683
Host tests passed; actual src/main.c compiled and linker/SELF/VPK generation completed. ZIP integrity passed. Validate exited 1 without shell trace after listing required entries; exact failing silent assertion cannot be proven from that log. Replace fragile host object string search with direct VitaSDK nm proof: active main object must reference browser_long_press and linked executable must define it. Keep all original VPK content/identity/checksum checks; enable shell tracing and retain symbol evidence with failure artifacts. No source gesture, voice or video changes in this increment. Next build still requires hardware test.

### Build #170 — confirmed script corruption
Run 47379641456 passed host tests and linked the VitaFlux executable, but failed in the new post-link shell check. Inspection of scripts/build-vita.sh confirmed duplicated script tails inside the two grep regular expressions (replacement-string handling of dollar/apostrophe). Reconstructed the tail from scratch, preserving the active-main undefined reference, linked definition, original RTC symbol validation, relocation output and VPK build. CI now checks shell syntax before compilation. No changes to runtime gesture code or other features.

### Build #172 hardware success — friend context ID correction
Owner confirmed long press now works on physical Vita. Reported incorrect Copy channel ID in friends context. Direct one-to-one DM rows now display Copy user ID and copy recipient_id, not conversation id; server channels and group DMs retain Copy channel ID. Existing dedicated Friends screen retains user ID; home right-hand friends list now opens the user context using the same online/offline ordering and scroll offsets as draw_friends_panel. Missing recipient IDs reject rather than copying an unrelated identifier. No touch timing or voice changes. Verify all three targets on hardware.

### Hardware feedback after long press fix — next UI increment
Owner reports all unmentioned functions apparently working (not exhaustive validation). Requested bookmark display, fullscreen GIF grid and animated preview, complete GIF playback, readable reply previews, smoother/faster scrolling, return to source reply via down arrow, larger touch-first context menus everywhere. This increment adds explicit saved-message/channel tabs and privacy-safe API counts; no definitive server-side bookmark failure confirmed. GIF picker 5x3 with official proxy preview formats, first-frame thumbnails and explicit animated preview before send. GIF/WebP animation samples across full timeline within existing texture budget; very large or unsupported media can still be static, full source frame fidelity not claimed. Reply preview font-aware height and newline normalization, jump-back source ID, faster direct scrolling. Message menus 54px rows with scroll, side/server menus 56–64px, rounded cards. Remaining: full context actions and icon parity, async GIF list/send (currently synchronous), exact gesture/animation hardware testing, all locale coverage, video and P2P stability, group P2P, background voice excluded. No official release.

### Build #177 — physical Vita test results (2026-12-04)
CI run 47389878194 completed successfully. Owner reports 5/8 checklist items approved: static GIF thumbnails, animated GIF preview, full GIF playback for tested media, reply layout without overlap, larger comfortable long-press menus. Three items are NOT CONFIRMED, not necessarily failed: saved messages visible in saved list, down arrow returns to source reply, improved scroll speed/smoothness. Preserve approved behavior; request new session log if saved messages still fail, and distinguish not tested from failed. No runtime source changes authorized by this result alone. No official release.

### Native video-reference visual pass (2026-12-05)
Owner approved a Fluxer-style interface without desktop window chrome, with the two uploaded desktop videos as visual references. Changes on experimental branch: flat charcoal palette sampled conceptually from the Portuguese desktop video (light theme retained), narrower channel/member panes, larger server banner integrated into shared list geometry, continuous composer surface preserving touch hitboxes, optional right member list with real Gateway group labels, presence, colors and activity, account/channel-checked role color for message authors when cached. Member icon toggles inline sidebar, R retains detailed member/mention drawer. No mouse/title-bar controls, new expensive effects, protocol/voice/GIF changes or official release. Test 960x544 with small/normal/large fonts, sidebar tap and long press, collapse/reopen, role data unavailable, server switch, banner/no banner, message and composer hitboxes, retained build 177 approvals. This is a first native visual pass, not a claim of pixel-exact or full feature parity. Three prior test items remain unconfirmed (favorites, reply return, scroll smoothness).

### Build #182 failure and focused GIF viewer (2026-12-05)
Host preparation failed on duplicate `build_rows(g, home)` anchor, run 47564687662. Apply the banner geometry to both input and draw call sites, with exact expected count of two. Keep source metadata and visual changes. Add an isolated focus-mode image cache key, validated and stripped before fetch, max 48 frames rather than 12 in chat, 192px maximum animation dimension and aligned 4 MiB texture budget per animation. Preserve timeline with bounded sampling, prioritize frame count over resolution in the viewer, retain static fallback for oversize/unsupported media. Draw only the lightbox rather than underlying conversation while open and disable low-battery idle delay there. No guaranteed FPS or all-frame playback for long GIFs. Verify open/close, loop duration, frame pacing, static media and image save, long press, other animation regressions, memory/voice coexistence. No hardware results yet, no release.
