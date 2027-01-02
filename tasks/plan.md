# Plano: áudio em segundo plano no Xbox Developer Mode

Investigação detalhada e referências: [docs/BACKGROUND-AUDIO.md](../docs/BACKGROUND-AUDIO.md).
Checklist vivo: [todo.md](todo.md). Evidências de dispositivo:
[docs/plans/BACKGROUND-AUDIO-RESULTS.md](../docs/plans/BACKGROUND-AUDIO-RESULTS.md).

**Encerrado em 2027-01-02 a pedido do usuário.** Áudio continua na Home e na Store, mas o
X-Amp é suspenso ao abrir o DOSBox Pure. Ver [resultados finais](../docs/plans/BACKGROUND-AUDIO-RESULTS.md#conclusão-2027-01-02).

## Objetivo e escopo

Permitir que o X-Amp, executado como aplicativo no Xbox Developer Mode, continue
reproduzindo uma playlist de áudio enquanto outro homebrew ou emulador está em
primeiro plano. Preservar FFmpeg, XAudio2, equalizador e preferências sempre que
possível. A viabilidade final e o impacto nos emuladores exigem teste no console,
sem depurador. Não pressupor suporte a jogos comerciais em Retail Mode.

Esta é uma investigação e um plano; nenhuma etapa abaixo foi implementada ou
validada no Xbox.

## Evidências e restrições

- A Microsoft documenta a capacidade `uap3:backgroundMediaPlayback` e o modelo
  UWP de um processo para Xbox. Seu exemplo oficial inclui XAudio2 entre as APIs
  compatíveis. Para uma API sem integração automática com MediaPlayer, habilitar
  SMTC, Play e Pause, tratar `ButtonPressed` e manter o estado de reprodução.
- A documentação do Xbox distingue apps de jogos: somente apps concorrentes
  podem permanecer em segundo plano; jogos são suspensos ou encerrados. O README
  atual orienta selecionar **Game** no Dev Home; isso deve ser reavaliado e o
  primeiro teste deve usar **App**. A presença de `expandedResources` no
  manifesto é um risco para investigar, não prova isolada da classificação ou
  da impossibilidade de concorrência. Comparar builds com e sem essa capability,
  sem removê-la permanentemente antes de medir o impacto nos visualizadores.
- A Microsoft documenta limite de 128 MB para apps Xbox em segundo plano e
  redução dentro de até dois segundos após mudança de limite; registrar
  `MemoryManager` e medir o limite real. As restrições não se aplicam sob o
  depurador do Visual Studio: validar sem depurador.
- `X-Amp/Audio/XAudio2Output.cpp` usa `CreateMasteringVoice` sem categoria
  explícita. O cabeçalho SDK usado pelo projeto define o padrão
  `AudioCategory_GameEffects`; avaliar `AudioCategory_Media` para áudio musical.
  A mixagem final também depende das categorias e do comportamento do emulador.
- `X-Amp/App/App.cpp` já interrompe os frames quando a janela fica invisível,
  mas não libera automaticamente renderer, texturas, visualizadores, atlas e
  recursos de vídeo. `EnteredBackground` não é o mesmo que `Suspending`.
  `PlayerUi::OnSuspend` pausa o motor, o que continua necessário analisar para
  suspensão real; não tratar suspensão como uma simples mudança de visibilidade.
- `PlayerUi::UpdateAndRender` consome `trackEndedSeq` e decide avançar a playlist.
  Sem frames, isso não acontece. A fila de comandos do probe também é drenada
  ali. Playlist, repeat/shuffle, índice e salvamento pertencem atualmente à UI:
  comandos do SMTC não devem depender dessa fila nem manipular a UI de outras
  threads. É preciso um único responsável serializado pelo estado de reprodução.
- `AudioEngine` já tem worker e fila para decodificar e alimentar XAudio2;
  o fluxo de vídeo mantém decoder, buffers e fila de até 16 frames. A política
  para vídeo em segundo plano deve ser explícita: fase inicial limitada a
  arquivos de áudio; avaliar separadamente áudio de arquivos de vídeo.
- `AppMemoryUsage` e `AppMemoryUsageLimit` já aparecem no status do probe, mas
  medições e transições de background precisam de logs independentes de frames.
  `std::vector::clear()` não garante liberação de capacidade: medir também o
  descarte real de buffers, recursos de GPU e atlas.

## Abordagem proposta

1. Instrumentar o aplicativo existente sem alterar a reprodução. Registrar
   categoria, tipo App/Game observado, foco/visibilidade, EnteredBackground,
   LeavingBackground, Suspending, uso/limite de memória e eventos de áudio.
   Obter linha de base com uma música, várias skins e um vídeo; documentar
   dispositivo, versão, classificação e depurador desligado.
2. Construir uma prova de conceito pequena, com capability, SMTC mínimo,
   XAudio2 e categoria Media. Primeiro verificar uma única faixa ao trocar para
   outro app e, depois, para um homebrew/emulador marcado Game. Registrar
   também comportamento de pause/resume via Guide e eventual final de faixa.
   Se falhar, separar falhas de classificação, lifecycle, recurso e SMTC.
3. Projetar um controlador de playback independente de frames, com estado e
   fila serializados. Tratar seleção, fim de faixa, repetição, shuffle e
   comandos SMTC no mesmo proprietário. A UI deve refletir snapshots, sem
   duplicar avanço nem acessar o motor a partir de callback de áudio.
   Comandos não devem ficar presos ao `ProcessOneAndAllPending`; provar que
   funcionam com UI invisível e em pausa. Definir política para arquivos
   ausentes e preservação de índice em atualizações concorrentes.
4. No limite de memória, suspender produção visual, liberar com segurança
   GPU, ImGui, atlas, buffers e decodificador de vídeo quando necessário; no
   retorno recriar recursos, restaurar a skin e sincronizar snapshots. Não
   bloquear o callback de memória indefinidamente esperando GPU ou threads.
   Medir os piores casos e manter margem, não apenas ficar em 127,9 MB.
5. Migrar estado/salvamento e integrar SMTC completo: Play, Pause, Stop,
   Next/Previous, estado, título/artista/duração quando disponível; callbacks
   encaminham comandos thread-safe e eventos são revogados no shutdown.
   Salvar sessão em transições, mesmo sem frames, com consistência e sem
   despertares excessivos. Confirmar semântica de fim de playlist, erros,
   repeat, shuffle e reconexão de arquivos USB.
6. Testar no Xbox Developer Mode em Release, sem debugger, com X-Amp como App:
   continuar som ao abrir homebrew como App e emulador como Game; ouvir efeitos
   do emulador, testar sua música e os controles do Guide; múltiplas faixas,
   formatos, EQ, 30–60 minutos, alternância repetida, pausa, retorno, remoção de
   USB, troca de áudio TV/headset, limite de memória e recuperação do renderer.
   Medir também desempenho/áudio do emulador. Se o sistema suspender ou
   finalizar, reportar a limitação e preservar estado; não prometer execução
   ilimitada em background.

## Decisões pendentes

- Depois de medir no console, manter ou retirar `expandedResources` e documentar
  os efeitos no desempenho e nos recursos de visualização. A capability
  `hevcPlayback`, que tem incompatibilidade documentada com jogos concorrentes,
  não está declarada no manifesto atual; não confundi-la com `expandedResources`.
- A reprodução de áudio de vídeos e o comportamento ao pausar em background
  dependem de validação de lifecycle e de produto; não presumir que o processo
  continue vivo quando nenhuma mídia está tocando.
- Revalidar a concorrência com cada homebrew/emulador escolhido: políticas do
  console, classificação do outro app, uso de áudio e recursos variam.

## Fontes

- [Background audio UWP](https://learn.microsoft.com/en-us/windows/uwp/audio-video-camera/background-audio)
- [Exemplo oficial: XAudio2 e SMTC](https://github.com/microsoft/Windows-universal-samples/tree/main/Samples/BackgroundMediaPlayback)
- [SMTC manual e requisitos mínimos](https://learn.microsoft.com/en-us/windows/uwp/audio-video-camera/system-media-transport-controls)
- [Xbox: arquitetura de apps de mídia](https://learn.microsoft.com/en-us/windows/uwp/apps-for-xbox/application-architecture)
- [Xbox: limites de recursos](https://learn.microsoft.com/en-us/windows/uwp/xbox-apps/system-resource-allocation)
- [Redução de memória no background](https://learn.microsoft.com/en-us/windows/uwp/launch-resume/reduce-memory-usage)
- [Categorias de áudio](https://learn.microsoft.com/en-us/uwp/api/windows.media.render.audiorendercategory)
- [Capacidade de reprodução 4K no Xbox](https://learn.microsoft.com/en-us/windows/uwp/audio-video-camera/hevc-xbox)
