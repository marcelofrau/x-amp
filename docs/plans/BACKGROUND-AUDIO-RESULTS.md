# Background audio — resultados de validação

Registro de evidências para o [checklist](../../tasks/todo.md) e a
[investigação](../BACKGROUND-AUDIO.md). **Nenhum teste no Xbox foi realizado
como parte da investigação inicial.** Não preencher como aprovado sem evidência.

## Verificação inicial da instrumentação no Windows

- 2027-01-02, versão 0.2.7.33, build Debug, Windows Desktop, sem debugger
  segundo `IsDebuggerPresent()`.
- `pwsh -NoProfile ./scripts/build.ps1`: compilação e testes passaram.
- `pwsh -NoProfile ./scripts/run.ps1 -SkipBuild`: a inicialização registrou
  `diagnostics_registered`, `startup_ready`, `leaving_background`,
  `window_focused`, `window_visible` e categoria XAudio2 `GameEffects`.
- Exemplo de `startup_ready`: `memory_bytes=352260096`,
  `limit_bytes=70785507328`, `playback_snapshot=playing`, `has_video=0`.
  Esses números são do PC, com a sessão existente, e **não representam o
  consumo, limite ou comportamento do Xbox**.
- Eventos de pressão/mudança de limite e transições completas no Xbox seguem
  pendentes. A classificação App/Game deve ser anotada manualmente no Dev Home;
  o log `xbox_app_type=not_detected` não tenta inferi-la.

## Verificação inicial de acesso ao console

- 2027-01-02: `pwsh -NoProfile ./scripts/xbox.ps1 status` consultou o Device
  Portal e identificou X-Amp `0.2.7.33` instalado, sem processo em execução.
- `pwsh -NoProfile ./scripts/probe.ps1 status -Xbox -TimeoutSec 4` terminou
  por timeout enquanto o processo estava parado; isso não testa o probe em
  execução ou background.
- `pwsh -NoProfile ./scripts/xbox.ps1 logs -Lines 300` recuperou logs
  persistidos com registros anteriores de inicialização e porta 8765 no
  Xbox. A presença do mesmo número de versão não comprova que a build
  instalada contenha a instrumentação nova; a validação dela continua pendente.

## Linha de base Xbox — 0.2.7.34, antes de mudar para App

- 2027-01-02: build **Release 0.2.7.34** instalada por Device Portal e iniciada
  no Xbox; `debugger_attached=0`. O tipo informado pelo log é
  `xbox_app_type=not_detected`. O usuário informou que o console normalmente
  define **Game** por padrão e iria alterar para App; a classificação efetiva
  desta execução não foi confirmada pelo probe.
- Em primeiro plano, com MP3 e visualizador ativos, `/status` respondeu na
  porta 8765 e mostrou aproximadamente 101 MiB usados, limite de 5120 MiB e
  estado `playing`. O log do XAudio2 registrou a categoria padrão
  `AudioCategory_GameEffects`. Uma amostra de 12 segundos mostrou UI em torno
  de 59–60 FPS. Esses valores são apenas desta execução.
- O usuário abriu outro homebrew e informou que a música parou imediatamente.
  Eventos no log, em UTC:
  - `10:55:06.825` — `window_unfocused`, áudio publicado como `playing`.
  - `10:55:13.448` — limite mudou de `5368709120` para `134217728` bytes,
    com `105299968` bytes em uso.
  - `10:55:13.523` — evento reportou limite de volta para `5368709120` bytes.
  - `10:55:13.542` — `suspending`, áudio publicado como `playing` no início
    do callback; às `10:55:13.604`, o log registrou suspensão.
- Após a troca, o probe HTTP expirou e `xbox.ps1 status` não listou o processo
  do X-Amp; o Device Portal ainda permitiu ler o log persistido. Esses dados
  não distinguem por si só processo suspenso de encerrado nem identificam uma
  causa única. Não foi registrado evento `entered_background` nessa sequência.
- Esta build **não declara backgroundMediaPlayback nem integra SMTC**, portanto
  não é prova de falha do recurso futuro. Próxima medição: repetir com o tipo
  **App** confirmado, mesmo build e, se possível, mesmo homebrew.

## Prova experimental Xbox — 0.2.7.35, tipo não confirmado

- Build Release com `backgroundMediaPlayback`, SMTC experimental de Play/Pause
  e saída `AudioCategory_Media`; `debugger_attached=0`. O tipo App/Game não foi
  confirmado; o usuário informou que o console tende a usar Game por padrão.
- O usuário informou que, ao sair para o Home, a música continuou. Ao abrir
  o **ScummVM**, a música parou. Não foi testado o Play/Pause do Guide.
- Em UTC, o log registrou `entered_background` e `window_hidden` às 11:00:19,
  com playback `playing`; às 11:00:19.725 o limite caiu de 5120 para 128 MiB
  e o uso era `107610112` bytes (aproximadamente 102,6 MiB). Às 11:00:24.862
  o limite voltou a 5120 MiB e às 11:00:24.956 houve `suspending`, com
  snapshot `playing`. Depois, o probe expirou e o Device Portal não listou o
  processo; os logs permaneceram acessíveis pelo Portal.
- A permanência abaixo do limite reportado nesse instante **não demonstra**
  que memória tenha causado a parada, nem exclui outra pressão de recursos.
  Também não confirma que a classificação Game tenha sido a causa. Testar
  novamente com X-Amp como **App** quando possível.
- A prova é restrita a uma faixa: avanço de playlist, controles remotos com
  UI invisível, restauração visual e comportamento ao suspender seguem abertos.

## Otimização posterior — verificação inicial antes do teste no Xbox

- Ao ocultar a janela, o renderizador sinaliza um fence e tenta por até 500 ms
  liberar texturas e buffers de upload de vídeo e skin, sem aguardar a GPU
  indefinidamente. Se o fence não completar, mantém os recursos.
- Ao retornar, o atlas é reenviado e o último quadro de vídeo disponível é
  restaurado, inclusive se estiver pausado. O decodificador de vídeo continua
  funcionando em segundo plano; não há garantia de consumo mínimo ou de ficar
  abaixo de 128 MiB. Visualizador, swap chain e atlas na CPU continuam retidos.
- `pwsh -NoProfile ./scripts/build.ps1 -Configuration Release` compilou e
  executou os testes existentes. Eles não exercitam a transição gráfica nem
  comprovam recuperação visual, áudio ou economia de memória no dispositivo.

## Teste Xbox — 0.2.7.36 com DOSBox Pure

- Release instalada no Xbox, sem debugger, classificação App/Game não
  detectada. O usuário ouviu a música continuar no Home e parar quando
  apareceu a splash do DOSBox Pure.
- Às 15:33:12 UTC, na entrada em background, o uso reportado era
  `160878592` bytes e o limite caiu para `134217728`. Às 15:33:13 o
  fence concluiu e o trim gráfico foi registrado com `160657408` bytes.
  Depois, o probe reportou 115 MiB com limite de 128 MiB. A queda posterior
  não pode ser atribuída inteiramente ao trim com essas medições.
- Às 15:34:21, o limite voltou a 5120 MiB e ocorreu `suspending`, com
  `119570432` bytes usados e snapshot de áudio `playing`. Às 15:34:55,
  após o usuário voltar ao X-Amp, os logs mostram uma nova inicialização;
  o probe identificou novo PID e a mesma faixa em `playing`. O resultado
  não demonstra por que o processo anterior saiu nem prova causa de memória.
- Como houve nova inicialização, este teste não comprovou restauração gráfica
  no mesmo processo após o trim. Avanço de faixa em background segue pendente.

## Retorno do Home — 0.2.7.36

- Na mesma execução iniciada às 15:34:55 UTC (PID 1456), o usuário voltou
  ao Home e retornou sem abrir outro app; informou que música e tela
  continuaram normais.
- Às 15:39:43 o log registrou `entered_background` e
  `background_graphics_trimmed`, com áudio `playing`; às 15:39:46 registrou
  `leaving_background`, `window_visible` e `foreground_graphics_restored`,
  ainda com áudio `playing`. O probe confirmou o mesmo processo em execução.
- Este teste usou MP3, sem vídeo; não comprova restauração de quadros de
  vídeo, economia com skin ativa ou continuidade ao abrir outro aplicativo.

## Conclusão (2027-01-02)

Investigação encerrada a pedido do usuário, sem solução para emuladores.

- **0.2.7.36, com `expandedResources`:** o Dev Home mostrava App, mas o limite seguiu em
  5120 MiB. Ao abrir o emulador, o X-Amp foi suspenso com cerca de 112 MiB em uso.
- **0.2.7.37, sem `expandedResources`:** limite de 1024 MiB, visualizador a 59,9 FPS. O
  DOSBox Pure também causou suspensão, com 111 MiB em uso e limite de 128 MiB.
- **Home e Store:** a música continuou. **Edge:** parou e voltou ao sair dele, sem
  suspensão no log; causa desconhecida.
- **Play/Pause do sistema:** os comandos chegaram e mudaram o estado da reprodução.
- **Media Player da Microsoft:** também parou com o DOSBox, mas estava como Game e o
  console negou a mudança para App. O teste não é conclusivo.
- **Não testado:** player mínimo com `MediaPlayer`, build sem `runFullTrust` e emulador
  rodando como App. Não há prova de que seja impossível, nem causa confirmada.

A remoção de `expandedResources` foi só um teste e não faz parte do código publicado.

## Ambiente de cada execução

- Data, build/commit, Debug ou Release:
- Modelo Xbox e versão do sistema:
- X-Amp classificado como App ou Game:
- `expandedResources` presente ou ausente:
- Depurador conectado: sim/não:
- Homebrew/emulador, versão e classificação App/Game:
- Arquivo/formato de teste, saída de áudio e origem da mídia:
- Caminho do log/registro, sem incluir senhas, tokens ou dados pessoais:

## Matriz

| Cenário | Resultado | Evidência / observações |
|---|---|---|
| X-Amp em primeiro plano, áudio e EQ | Pendente | — |
| Sair para Dev Home | Pendente | — |
| Trocar para outro app | Pendente | — |
| Trocar para emulador/homebrew marcado Game | Pendente | — |
| Play/Pause no Guide | Pendente | — |
| Próxima/anterior no Guide e fim de faixa | Pendente | — |
| Repeat Off/All/One e shuffle | Pendente | — |
| Pausar em background, aguardar e retomar | Pendente | — |
| Voltar ao X-Amp; restaurar visualizador e skin | Pendente | — |
| Memória e novo limite, antes/depois da transição | Pendente | — |
| Teste de duração 30–60 minutos | Pendente | — |
| Impacto no desempenho e áudio do emulador | Pendente | — |
| Remoção da mídia USB durante reprodução | Pendente | — |
| Troca TV/headset e perda de dispositivo | Pendente | — |
| Áudio de um arquivo com vídeo | Pendente; fora da prova inicial | — |

Para cada falha: registrar horário, ação, comportamento esperado/observado,
mensagem de erro, último evento de lifecycle, memória/limite e como reproduzir.
