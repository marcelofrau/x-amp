# Background audio no Xbox Developer Mode — investigação

**Encerrado em 2027-01-02 a pedido do usuário.** Áudio continua na Home e na Store, mas o
X-Amp é suspenso ao abrir o DOSBox Pure. Ver [resultados finais](plans/BACKGROUND-AUDIO-RESULTS.md#conclusão-2027-01-02).

**Status original:** investigação e planejamento, sem implementação ou validação de
áudio em segundo plano no Xbox. **Data:** 2027-01-02.

**Objetivo:** ouvir uma playlist do X-Amp enquanto outro homebrew ou emulador
está em primeiro plano no mesmo console, permanecendo no Developer Mode.
Jogos comerciais do ambiente Retail não fazem parte deste escopo.

**Acompanhamento:** [checklist de implementação](../tasks/todo.md) e
[plano técnico](../tasks/plan.md). Os resultados dos testes no console devem ser
registrados em [resultados](plans/BACKGROUND-AUDIO-RESULTS.md).

## Instrumentação inicial

O X-Amp registra eventos `lifecycle` na inicialização, mudança de visibilidade,
foco, entrada/saída de background, suspensão/retomada e mudanças de pressão ou
limite de memória. Os snapshots incluem uso/limite em bytes e estado publicado
do áudio; o estado é uma fotografia e pode anteceder o processamento de um
comando assíncrono. A saída XAudio2 registra a categoria padrão usada.
`debugger_attached` identifica o estado observado na inicialização;
`xbox_app_type=not_detected` exige anotar manualmente a classificação no Dev
Home. Esses registros não habilitam playback em background.

Para a linha de base, instalar uma build Release no Xbox, sem debugger:

```powershell
pwsh ./scripts/deploy-xbox.ps1 -Build -NoBump -SkipCertificateCheck
```

Esse comando compila, empacota e instala no console configurado em `.env`;
`-SkipCertificateCheck` é destinado ao certificado HTTPS do próprio Device
Portal. Em Dev Home, anotar se o X-Amp está como **App** ou **Game**, reproduzir
uma faixa e alternar para Home/outro app. Repetir com as skins e vídeo descritos
no plano e coletar `LocalState/logs/xamp.log` pelo explorador de arquivos do
Device Portal. Registrar resultados e versões na matriz, sem incluir dados
privados. A linha de base atual pode pausar a música; isso é esperado e não é
teste de áudio em background já implementado.

## Acesso remoto e probes existentes

Há dois canais independentes:

1. **Probe do X-Amp:** servidor HTTP da aplicação, normalmente na porta 8765,
   executado em uma thread própria. Os comandos abaixo usam o IP de `.env`;
   alternativamente, `-Url http://<ip>:<porta>` define o destino:

   ```powershell
   pwsh ./scripts/probe.ps1 status -Xbox
   pwsh ./scripts/probe.ps1 diag -Xbox
   pwsh ./scripts/probe.ps1 perf -Xbox
   pwsh ./scripts/probe.ps1 logs -Xbox -Tail 150
   pwsh ./scripts/probe.ps1 playlist -Xbox
   ```

   `/status` inclui memória atual/limite e snapshot de playback; `/perf`
   oferece métricas e contadores como underruns. `/logs` lê o log do app.
   O servidor tenta as portas 8765–8768; o script usa 8765 por padrão, então
   se houver conflito conferir no log a porta escolhida e passar `-Url`.
2. **Xbox Device Portal:** canal do console, independente do probe do app,
   usado por `scripts/xbox.ps1` com credenciais locais de `.env`:

   ```powershell
   pwsh ./scripts/xbox.ps1 status
   pwsh ./scripts/xbox.ps1 logs -Lines 150
   pwsh ./scripts/xbox.ps1 screenshot -Out build/xbox-shot.png
   ```

   O Portal pode permitir consultar processo e recuperar logs depois que o
   app foi suspenso ou terminou, desde que o console e o Portal estejam
   acessíveis. Uma captura do Portal mostra a tela atual, não necessariamente
   o X-Amp quando ele está em background.

### Limitações para o projeto de background

- O probe só responde enquanto o processo e sua thread estão executando e a
  rede permite acesso. Um timeout sozinho não prova se houve suspensão,
  término, bloqueio de rede ou mudança de porta; correlacionar com o Portal e
  os logs persistidos.
- `/status` usa snapshot do motor de áudio e mede memória ao receber a
  requisição, mas os campos da UI são atualizados por frames e podem ficar
  antigos quando a janela está invisível. Rendimentos da UI em `/perf` também
  não indicam progresso do áudio em background.
- `/play`, `/pause`, `/stop`, `/next`, `/prev` e `/seek` confirmam que o comando
  foi **enfileirado**, não que foi executado. Atualmente a fila é drenada por
  `PlayerUi::UpdateAndRender()`, que não roda com a janela invisível; esses
  comandos não servem ainda para controlar playback em background.
- `/dump` captura o último frame de vídeo decodificado, não uma screenshot
  geral do player. Para tela/visualizadores, usar o Device Portal em primeiro
  plano.
- O probe HTTP escuta em todas as interfaces e não possui autenticação de
  usuário nem criptografia. `X-XAmp-Control: 1` não é uma senha; além disso,
  `/mode` e `/perf?reset=1` alteram diagnóstico via GET. Logs, playlist,
  caminhos e configuração podem revelar dados locais. Usar apenas em rede
  confiável; não expor a porta na internet. Avaliar proteção e ativação
  explícita antes de ampliar o probe.
- A existência do probe não concede execução em background: se o sistema
  suspender o processo, a thread do servidor também para.

### Projetos irmãos consultados

- X-Files: `XFiles/Services/ProbeServer.cs` usa servidor em thread separada
  para manter logs/saúde acessíveis mesmo com a UI ocupada.
- Gopher64: `uwp/host/probe_server.cpp` e `scripts/uwp/probe.ps1` seguem
  convenção semelhante para estado, memória, performance e logs.
- Ymir: `apps/ymir-sdl3/src/platform/uwp/rest_probe.cpp` separa endpoints de
  saúde, performance e áudio. As regras do projeto exigem que o usuário faça
  deploy/execução manual; não foi iniciada nem consultada uma instância Ymir.

São referências de observabilidade, não evidência de que o probe do X-Amp
continue respondendo ou possa controlar áudio enquanto estiver em background.

## Conclusão e limites da investigação

A plataforma UWP oferece áudio em segundo plano no Xbox enquanto outro app ou
jogo está ativo. O exemplo oficial da Microsoft inclui **XAudio2** entre as APIs
compatíveis. Portanto, preservar o pipeline atual FFmpeg → DSP/EQ → XAudio2 é
um caminho fundamentado; não precisamos trocar preventivamente para MediaPlayer.

Isso não demonstra que o X-Amp atual já funcione em background, nem garante a
convivência com todo emulador: classificação App/Game, consumo de memória,
lifecycle e categorias de áudio precisam ser testados no console. O plano começa
por uma prova de conceito de uma faixa antes de uma refatoração maior.

## Requisitos documentados pela Microsoft

| Tema | Requisito ou orientação | Fonte |
|---|---|---|
| Áudio em background | Declarar `uap3:backgroundMediaPlayback`; UWP suporta o modelo de um processo no Xbox. | [Background audio][background] |
| XAudio2 | O exemplo oficial lista XAudio2, AudioGraph, MediaPlayer e HTML Audio entre as APIs habilitadas. Para APIs sem integração automática, o app deve integrar o SMTC. | [Exemplo oficial][sample] |
| SMTC mínimo | Habilitar o controle, habilitar Play e Pause e tratar `ButtonPressed`; publicar o estado de reprodução. Sem a integração mínima, o sistema pode parar o áudio ao ir para background. | [SMTC manual][smtc], [exemplo][sample] |
| Guia do Xbox | O SMTC permite controlar o app pelo Guide sem retorná-lo ao primeiro plano. | [Arquitetura Xbox][xbox-media] |
| App versus Game | A documentação de recursos distingue apps concorrentes de jogos, que são suspensos/encerrados em background. Testar o X-Amp como **App** no Dev Home. | [Recursos Xbox][resources] |
| Memória | A documentação informa 128 MB para apps Xbox em background; o limite efetivo deve ser lido do sistema. No Xbox, exceder o novo limite por dois segundos pode levar à suspensão ou término. | [Recursos Xbox][resources], [redução de memória][memory] |
| Testes | A documentação informa que as restrições de memória descritas não se aplicam sob o depurador do Visual Studio. Validar o cenário real sem debugger. | [Recursos Xbox][resources] |
| Lifecycle | `EnteredBackground` e `LeavingBackground` são transições distintas de `Suspending`/`Resuming`; uso e limite de memória podem mudar antes da suspensão. | [Background audio][background], [EnteredBackground][entered] |
| Categoria de áudio | A categoria informa ao sistema a natureza do fluxo e influencia prioridades/mixagem. Apps de música devem avaliar `Media`; a resposta do outro app também importa. | [AudioRenderCategory][category], [XAudio2][xaudio] |

As regras e limites documentados são base para o projeto de testes, não uma
garantia de que todos os cenários de homebrew se comportem da mesma maneira.

## Estado atual do X-Amp — evidência no código

| Área | O que existe hoje | Consequência para o objetivo |
|---|---|---|
| Manifesto | `X-Amp/Package.appxmanifest` não declara `backgroundMediaPlayback`; declara `expandedResources`. | Falta habilitar o cenário documentado. O efeito de `expandedResources` no nosso caso requer teste separado. |
| Tipo no Dev Home | O `README.md` atual orienta selecionar **Game**. | Essa orientação conflita com o tipo de experiência concorrente pretendida; não mudar a instrução definitivamente antes de validar **App** e impacto de desempenho. |
| Saída | `X-Amp/Audio/XAudio2Output.cpp`, `Initialize()`, chama `CreateMasteringVoice(&m_masteringVoice)` sem categoria explícita. | O cabeçalho `xaudio2.h` do SDK 10.0.26100.0 instalado define `AudioCategory_GameEffects` como padrão. Comparar com `AudioCategory_Media` no console. |
| Frame loop | `X-Amp/App/App.cpp`, `Run()`, deixa de renderizar quando `m_visible` é falso e espera eventos do dispatcher. | Já evita desenhar em janela oculta, mas não libera por si só todos os recursos nem executa lógica presa ao frame. |
| Playlist | `X-Amp/UI/PlayerUi.cpp`, `UpdateAndRender()`, observa `trackEndedSeq` e chama `PlayNext(true)`; `PlayNext` e a playlist pertencem à UI. | Em background, a reprodução pode chegar ao fim da faixa sem avançar. |
| Comandos | `PlayerUi::DrainProbeCommands()` é chamado em `UpdateAndRender()`; `AudioEngine` tem worker e fila próprios. | Encaminhar SMTC para a fila de UI existente não é suficiente enquanto não há frames. É preciso comando serializado independente da renderização. |
| Suspensão | `App::OnSuspending()` chama `PlayerUi::OnSuspend()`, que salva e envia `AudioEngine::OnSuspend()`; o worker pausa a saída. | Não confundir ficar invisível com suspensão real. Se o sistema suspender o processo, código de playback não continuará executando; tratar persistência e retomada. |
| Recursos gráficos | `D3D12Renderer::Shutdown()` e `VisualHost::Close()` já liberam recursos, e `App::RecoverRenderer()` já recria renderer e atlas. | Há peças reaproveitáveis, mas elas ainda não constituem uma política de liberação/restauração de background validada. |
| Vídeo | `FFmpegDecoder` mantém decoder e fila de até 16 frames; `AudioEngine` mantém buffers RGBA. | Vídeos podem aumentar memória e trabalho em background. Primeira prova deve usar arquivo exclusivamente de áudio; áudio de vídeo é etapa/decisão separada. |
| Telemetria | `App::BuildStatusJsonForProbe()` e `LogSystemResources()` usam `MemoryManager::AppMemoryUsage()` e `AppMemoryUsageLimit()`. | Já há base para medição, mas faltam amostras e eventos de transição independentes do frame. |
| Persistência | Configuração e playlist são salvas por `PlayerUi::SaveConfig()`/`SavePlaylist()` e o autosave é acionado no frame. | Definir um único proprietário do estado e salvar também em transições background, sem depender de desenho. |

O exemplo do SDK usado na investigação fica no computador de desenvolvimento,
em `Windows Kits/10/Include/10.0.26100.0/um/xaudio2.h`, na assinatura de
`IXAudio2::CreateMasteringVoice`. Isso confirma o argumento **default** para
este SDK; não é uma medição de áudio do Xbox.

## Riscos e decisões em aberto

1. **Classificação e recursos exclusivos:** testar X-Amp como App e como Game
   apenas em ambiente controlado. Comparar com/sem `expandedResources`; a
   capability não comprova, por si só, a classificação efetiva nem um bloqueio.
   Verificar também perda de desempenho dos visualizadores.
2. **Não confundir capabilities:** a incompatibilidade documentada de
   reprodução 4K concorrente com jogos refere-se a `hevcPlayback`, que não
   aparece no manifesto atual. Ela não é prova de incompatibilidade de
   `expandedResources`. Ver [4K no Xbox][hevc] e [Game Mode][game-mode].
3. **Memória e prazo:** medir antes/depois de cada liberação, incluindo atlas,
   recursos D3D, frames de vídeo e buffers no heap. `vector::clear()` pode
   manter capacidade. Não bloquear indefinidamente callbacks aguardando GPU.
4. **Concorrência e estado:** definir um proprietário serializado de playback
   e playlist. Evitar avanço duplicado no retorno à UI, corrida entre Next e
   fim de faixa e mutações de UI a partir de callbacks do sistema.
5. **Quando o áudio não está tocando:** não presumir que o processo continue
   vivo em pausa ou após o fim da playlist. Verificar no dispositivo como
   retomar pelo Guide e o que acontece após suspensão/término do processo.
6. **Áudio do emulador:** efeitos, música do jogo, volume e ducking dependem
   também das categorias e políticas do emulador. Registrar por aplicativo.
7. **Vídeo:** escolher e testar separadamente a política para áudio de arquivos
   com vídeo, desligamento do decoder visual e restauração de posição/frames.
8. **Confiabilidade:** desconexão de USB, perda de dispositivo de áudio, uso de
   repeat/shuffle, dados ausentes e desligamento inesperado não podem depender
   da presença da interface.

## Abordagem e critérios de aceitação

A sequência detalhada está em [plan.md](../tasks/plan.md); o checklist vivo e
seus critérios por etapa estão em [todo.md](../tasks/todo.md). Resumo:

1. **Linha de base:** registrar eventos e memória no Xbox com depurador
   desligado, identificando build, dispositivo e classificação App/Game.
2. **Prova de conceito:** uma faixa em XAudio2, capability + SMTC mínimo e
   categoria de mídia; trocar para homebrew/App e emulador/Game, testar Guide e
   medir memória. Registrar falha também é um resultado válido.
3. **Controlador sem frames:** testes automatizados para fim de faixa,
   comandos, repeat/shuffle, erros e UI invisível.
4. **Memória e retorno:** cumprir o limite observado com margem e restaurar UI,
   visualizador e skin sem interromper indevidamente o áudio.
5. **SMTC e sessão:** estado e metadados coerentes; controles e persistência
   funcionam com UI invisível e sem processar o mesmo evento duas vezes.
6. **Aceitação:** em Release e sem debugger, testar homebrews escolhidos,
   formatos, EQ, transições, pausas, troca de saída, desconexão de USB e
   reprodução de 30–60 minutos, medindo impacto no emulador.

Cada etapa só deve ser marcada como concluída com comando, log ou observação
registrada. Não é necessário alterar dados pessoais ou apagar playlists para
os testes: usar cópias e mídia de teste.

## Referências

- [Microsoft: áudio em segundo plano no UWP][background].
- [Microsoft: exemplo BackgroundMediaPlayback, incluindo XAudio2 e SMTC][sample].
- [Microsoft: controle manual de System Media Transport Controls][smtc].
- [Microsoft: arquitetura de apps de mídia no Xbox][xbox-media].
- [Microsoft: recursos de apps e jogos UWP no Xbox][resources].
- [Microsoft: redução de memória ao entrar em background][memory].
- [Microsoft: CoreApplication.EnteredBackground][entered] e
  [CoreApplication.LeavingBackground][leaving].
- [Microsoft: categorias de fluxo de áudio][category] e
  [categorias no XAudio2][xaudio].
- [Microsoft: Game Mode e `expandedResources`][game-mode].
- [Microsoft: reprodução 4K e `hevcPlayback`][hevc].
- [Microsoft: funcionamento do Developer Mode][devmode].

[background]: https://learn.microsoft.com/en-us/windows/uwp/audio-video-camera/background-audio
[sample]: https://github.com/microsoft/Windows-universal-samples/tree/main/Samples/BackgroundMediaPlayback
[smtc]: https://learn.microsoft.com/en-us/windows/uwp/audio-video-camera/system-media-transport-controls
[xbox-media]: https://learn.microsoft.com/en-us/windows/uwp/apps-for-xbox/application-architecture
[resources]: https://learn.microsoft.com/en-us/windows/uwp/xbox-apps/system-resource-allocation
[memory]: https://learn.microsoft.com/en-us/windows/uwp/launch-resume/reduce-memory-usage
[entered]: https://learn.microsoft.com/en-us/uwp/api/windows.applicationmodel.core.coreapplication.enteredbackground
[leaving]: https://learn.microsoft.com/en-us/uwp/api/windows.applicationmodel.core.coreapplication.leavingbackground
[category]: https://learn.microsoft.com/en-us/uwp/api/windows.media.render.audiorendercategory
[xaudio]: https://learn.microsoft.com/en-us/windows/win32/xaudio2/xaudio2-redistributable
[game-mode]: https://learn.microsoft.com/en-us/previous-versions/windows/desktop/gamemode/game-mode-portal
[hevc]: https://learn.microsoft.com/en-us/windows/uwp/audio-video-camera/hevc-xbox
[devmode]: https://learn.microsoft.com/en-us/windows/uwp/xbox-apps/devkit-activation
