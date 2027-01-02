# Áudio em segundo plano — tarefas propostas

Plano detalhado: [plan.md](plan.md). Investigação:
[BACKGROUND-AUDIO.md](../docs/BACKGROUND-AUDIO.md). Resultados:
[BACKGROUND-AUDIO-RESULTS.md](../docs/plans/BACKGROUND-AUDIO-RESULTS.md).
Marcar cada item somente com evidência; as otimizações de memória foram
autorizadas em paralelo à investigação da prova de conceito.

**Encerrado em 2027-01-02 a pedido do usuário.** Áudio continua na Home e na Store, mas o
X-Amp é suspenso ao abrir o DOSBox Pure. Ver [resultados finais](../docs/plans/BACKGROUND-AUDIO-RESULTS.md#conclusão-2027-01-02).

## Investigação inicial
- [x] Levantar requisitos oficiais e mapear os pontos relevantes do código.
- [x] Registrar referências, riscos e dúvidas em `docs/BACKGROUND-AUDIO.md`.
- [ ] Validar os requisitos e o comportamento real no Xbox Developer Mode.

## 1. Linha de base no Xbox
- [x] Adicionar logs de lifecycle, memória, estado de áudio, categoria padrão e presença de depurador.
  Evidência: `pwsh -NoProfile ./scripts/build.ps1` passou; execução no Windows registrou
  `diagnostics_registered`, `startup_ready`, `leaving_background`, foco/visibilidade e
  `AudioCategory_GameEffects`. Isso não valida o Xbox nem os eventos de pressão de memória.
- [ ] Registrar classificação App/Game, ciclo de vida, memória e categoria de áudio.
- [ ] Medir com música, skins e vídeo, sem depurador.
- [ ] Verificar probe HTTP e Device Portal em primeiro plano, durante a
  transição e após suspensão/término; registrar porta real, resposta e timestamps.
- Evidência parcial: `0.2.7.34` Release no Xbox, sem debugger, mediu MP3
  em primeiro plano e transição para homebrew; probe respondeu antes e
  expirou depois, enquanto o Device Portal recuperou logs. Tipo App/Game
  não confirmado; detalhes em `docs/plans/BACKGROUND-AUDIO-RESULTS.md`.
- Verificação: logs no Xbox identificam eventos e uso/limite antes e depois de mudar de app.
- Dependências: nenhuma. Arquivos prováveis: `X-Amp/App/App.cpp`, `X-Amp/Audio/XAudio2Output.cpp`.

## 2. Prova de conceito de uma faixa
- [x] Habilitar backgroundMediaPlayback, SMTC mínimo e categoria de mídia em build de teste.
- Evidência: Release 0.2.7.35 no Xbox inicializou SMTC e XAudio2 com categoria Media.
- [ ] Validar troca para app e emulador; comparar App/Game e capability expandedResources.
- Evidência parcial: o usuário ouviu a música continuar no Home, mas ela parou
  ao abrir o ScummVM; o log mostra suspensão. Tipo do X-Amp não confirmado;
  detalhes em `docs/plans/BACKGROUND-AUDIO-RESULTS.md`.
- Verificação: áudio continua por uma faixa e Play/Pause do Guide funciona no Xbox sem depurador.
- Dependências: 1. Arquivos prováveis: manifesto, `X-Amp/App/`, `X-Amp/Platform/`, `X-Amp/Audio/`.

## Checkpoint: viabilidade
- [ ] Registrar resultados, limite real e decisão sobre XAudio2 e classificação.
- [ ] Revisar com usuário antes da refatoração de playlist.

## 3. Playlist independente de frames
- [ ] Centralizar propriedade e comandos de playback/playlist fora da renderização.
- [ ] Cobrir transições, repeat/shuffle, erros, comandos e concorrência.
- [ ] Fazer comandos remotos e SMTC funcionarem sem frames e distinguir
  comando enfileirado de comando executado; não depender de `/status` da UI.
- Verificação: testes automatizados avançam faixas e aceitam comandos com UI invisível.
- Dependências: checkpoint. Arquivos prováveis: `X-Amp/Core/`, `X-Amp/Audio/`, `X-Amp/UI/`, testes.

## 4. Memória e ciclo de vida
- [ ] Reduzir recursos gráficos, atlas e vídeo sob limite; reconstruí-los no retorno.
- Parcial: ao ocultar a janela, um fence não bloqueante permite liberar texturas
  e buffers de upload de vídeo e skin; ao retornar, o atlas e o último quadro
  disponível são reconstruídos. Se o fence não concluir em 500 ms, a liberação
  é ignorada. Build Release e testes existentes passaram; falta validar no Xbox.
- Pendente: visualizador, swap chain, atlas na CPU, buffers/decodificação de
  vídeo e medições reais. O decodificador permanece ativo para preservar áudio.
- [ ] Tratar mudanças de limite, background, suspensão real e falhas.
- Verificação: logs mostram margem abaixo do limite em até dois segundos, sem travar retorno ou áudio.
- Dependências: checkpoint e coordenação com 3. Arquivos prováveis: `X-Amp/App/`, `X-Amp/Platform/`, `X-Amp/Audio/`.

## 5. Integração e persistência
- [ ] Integrar controles e metadados SMTC ao controlador, com callbacks seguros.
- [ ] Preservar sessão ao mudar de estado e quando UI está invisível.
- Verificação: controles do Guide, reabertura e teste de concorrência preservam estado sem duplicar comandos.
- Dependências: 3 e 4. Arquivos prováveis: `X-Amp/Platform/`, `X-Amp/Core/`, `X-Amp/UI/`, testes.

## 6. Aceitação no dispositivo
- [ ] Executar matriz de homebrews, formatos, pause/resume, USB, TV/headset e 30–60 minutos.
- [ ] Medir memória, falhas de áudio e impacto no emulador, sem debugger.
- [ ] Validar dados do probe contra logs persistidos e Device Portal, inclusive
  quando o processo ficar inacessível; documentar limites e segurança da rede.
- Verificação: áudio e transições funcionam, retorno restaura UI e falhas são registradas.
- Dependências: 5. Evidências: logs e resultados de testes anotados em `docs/plans/`.
