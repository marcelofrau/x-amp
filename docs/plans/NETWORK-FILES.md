# Plano: arquivos em rede e nuvem

**Status:** planejado em 2027-01-02, nada implementado; a execução começa quando o usuário
pedir, pela tarefa 1. Ordem definida por ele: **SMB, SFTP, FTP/FTPS, WebDAV e, por
último, nuvem.** Substitui
a linha "SMB/NFS" de [STREAMING.md](../STREAMING.md). HLS, DLNA e rádio seguem fora.

## Objetivo

Navegar em servidores da rede local (SMB, WebDAV, FTP/FTPS, SFTP) e, em etapas
posteriores, em serviços de nuvem pelo browser do X-Amp, tocar direto (sem baixar
antes), adicionar à playlist e reencontrar essas faixas ao reabrir o app.

"SSH" aqui significa **SFTP**, que é a transferência de arquivos sobre SSH. Terminal
e SCP ficam fora. O acesso é somente leitura: sem upload, renomear ou apagar.

## O que já existe

| Peça | Estado |
|---|---|
| Conexões e senhas | `Platform/XFilesImport.cpp` importa do X-Files perfis `smb`, `ftp`, `ftps`, `sftp`, `webdav`; metadados em LocalSettings, senha no `PasswordVault`. Nada lê esses perfis ainda; o fluxo entre os dois apps consta como não validado no Xbox. |
| Leitura | `FFmpegDecoder::Open` já usa AVIO próprio (`AvioReadPacket`/`AvioSeek`), mas preso a um `HANDLE` local. É o ponto de encaixe. |
| Browser | `PlayerUi::RefreshBrowserDir` lista de forma síncrona na thread da UI; com rede, travaria a tela. |
| Playlist | `ParseM3u8` descarta o que `FileExists` não encontra; faixas de rede sumiriam ao reabrir. |
| Caminhos | `JoinWindowsPath`, `ParentDirectoryPath` e `PathIsInsideFolder` assumem caminhos Windows. |
| Manifesto | `internetClient` e `privateNetworkClientServer` já declarados. |
| FFmpeg 8.1.2 | Binário com `http`, `https`, `tls` e `ftp`; sem `sftp` nem `smb`. |
| Referência | O X-Files implementa os quatro protocolos, mas com bibliotecas C# que não servem aqui. As lições servem. |

## Decisões propostas

1. **Uma interface, não quatro integrações.** `IFileSource` (ler, buscar posição,
   tamanho, cancelar) alimenta o AVIO; `IRemoteFileSystem` (listar, consultar, abrir)
   alimenta o browser. O arquivo local vira a primeira implementação de `IFileSource`.
2. **Bibliotecas:**

   | Protocolo | Biblioteca | Licença |
   |---|---|---|
   | SMB2/3 | libsmb2 | LGPL-2.1 |
   | WebDAV, FTP, FTPS | libcurl + OpenSSL | curl / Apache-2.0 |
   | SFTP | libssh2 + OpenSSL | BSD-3 / Apache-2.0 |

   Não usar os protocolos do FFmpeg: eles não cobrem navegação nem SMB/SFTP, e
   haveria dois caminhos de erro, senha e cancelamento. Instalar por vcpkg com versões
   fixas e triplet `x64-uwp`. **Todas já compilaram para UWP x64** (ver
   "Bibliotecas"); falta provar que conectam no Xbox.
3. **Endereço sem senha:** `xamp-net://<id da conexão>/<caminho codificado>` na
   playlist e nos logs. Senha só no `PasswordVault`.
4. **Nada de rede na thread da UI.** Uma thread por sessão, timeout em tudo,
   cancelamento ao trocar de faixa, fechar o browser ou suspender.
5. **Leitura antecipada com teto fixo** para absorver oscilação. Começar em 4 MB para
   áudio e 16 MB para vídeo, e ajustar com medição.
6. **Segurança:** TLS validado por padrão. Certificado próprio e chave SSH nova exigem
   confirmação da impressão digital; se ela mudar depois, bloquear e avisar. Mostrar
   aviso em FTP e WebDAV sem TLS, que enviam a senha sem proteção. Não copiar do
   X-Files a aceitação de qualquer certificado.

## Tarefas

Cada tarefa termina com `pwsh ./scripts/build.ps1` passando.

### Fase 0: provar no Xbox

- [ ] **1. Dependências em UWP.** Levar para o repositório o `vcpkg.json` já testado e
  incluir as DLLs no pacote. *Aceite:* build Release e CI passam; no Xbox, um teste
  temporário via probe conecta em SMB (445), HTTP, FTP e SFTP e lê 1 MB de cada.
  *Arquivos:* `vcpkg.json`, `X-Amp/CMakeLists.txt`, `scripts/`, `.github/workflows/ci.yml`.

**Checkpoint A:** se uma biblioteca falhar, decidir a troca ou o corte daquele protocolo
antes de continuar.

### Fase 1: base, sem mudança visível

- [ ] **2. `IFileSource` no decoder.** *Aceite:* arquivos locais tocam, buscam posição e
  extraem metadados como antes; cancelar interrompe uma leitura bloqueada.
  *Arquivos:* `Audio/FFmpegDecoder.*`, `Platform/FileSource.*`.
- [ ] **3. Endereços de rede em Core.** Interpretar, montar, subir pasta e codificar.
  *Aceite:* testes cobrem espaço, acento, `#`, `%`, `..` e raiz; senha nunca aparece.
  *Arquivos:* `Core/NetworkPath.*`, `tests/`.
- [ ] **4. Leitura antecipada.** *Aceite:* testes com fonte falsa cobrem lentidão, busca,
  fim de arquivo, erro e cancelamento, sem passar do teto de memória.
  *Arquivos:* `Core/ReadAhead.*`, `tests/`.
- [ ] **5. Ler as conexões salvas.** Separar o armazenamento do `XFilesImport`.
  *Aceite:* conexões já importadas aparecem; senha vem só do cofre.
  *Arquivos:* `Platform/NetworkConnections.*`, `Platform/XFilesImport.*`.

### Fase 2: SMB de ponta a ponta

- [ ] **6. Cliente SMB.** Listar compartilhamentos e pastas, abrir, ler, buscar.
  *Aceite:* funciona com Windows e Samba; senha errada, servidor desligado e pasta
  inexistente geram mensagens distintas. *Arquivos:* `Platform/Net/SmbFileSystem.*`.
- [ ] **7. Browser assíncrono com "Network".** *Aceite:* a UI mantém o FPS durante uma
  conexão lenta; B cancela; há estados de carregando, erro e tentar de novo.
  *Arquivos:* `UI/PlayerUi.cpp`, `UI/PlayerUi.h`, `Core/BrowserModel.*`.
- [ ] **8. Playlist e reprodução.** *Aceite:* tocar, adicionar pasta e reabrir o app
  preservam faixas de rede mesmo com o servidor desligado; faixa inacessível mostra erro
  e avança, sem repetir em ciclo infinito.
  *Arquivos:* `Core/Playlist.*`, `Audio/AudioEngine.*`, `UI/PlayerUi.cpp`.

**Checkpoint B (Xbox):** FLAC por 30 minutos sem cortes, vídeo 1080p com busca, Wi-Fi
desligado no meio e suspensão/retorno. **Já dá para lançar só com SMB.**

### Fase 3: demais protocolos

- [ ] **10. Confiança de certificado e chave SSH.** *Aceite:* primeira conexão pergunta,
  a segunda não, e uma chave trocada é bloqueada.
- [ ] **11. SFTP.** Senha primeiro. *Aceite:* lista, toca e busca em OpenSSH.
- [ ] **12. FTP e FTPS.** Modo passivo, MLSD com alternativa LIST, busca por REST.
  *Aceite:* funciona com vsftpd e FileZilla Server; sem REST, toca sem busca.

- [ ] **9. WebDAV e WebDAVS.** PROPFIND e leitura por faixa (Range). *Aceite:* lista e
  busca em Nextcloud ou Apache; servidor sem Range toca sem busca e avisa.

Fazer na ordem acima: 10, 11, 12 e 9. A 10 vem primeiro porque SFTP e TLS dependem dela.

### Fase 4: acabamento

- [ ] **13. Criar, editar e remover conexões no X-Amp**, com teclado virtual do Xbox e
  botão de testar. *Aceite:* fluxo completo só com o controle; remover apaga a senha.
- [ ] **14. Legendas externas e documentação.** *Aceite:* legendas ao lado de vídeos em
  rede são achadas; README, licenças, STREAMING e DECISIONS atualizados.

**Checkpoint C:** matriz dos protocolos no Xbox e revisão dos logs em busca de senhas.

### Fase 5: nuvem sem integração própria

- [ ] **15. Nuvem via rclone no PC.** `rclone serve webdav` publica Google Drive,
  OneDrive, Dropbox e dezenas de outros como WebDAV, que a tarefa 9 já lê. *Aceite:* guia
  e script opcional no PC; listar, tocar e buscar um FLAC e um MKV do Google Drive.
  *Limite:* o PC precisa ficar ligado. Exigir usuário, senha e rede confiável.
- [ ] **16. Nextcloud com login pelo celular.** Login Flow v2: o app mostra o endereço em
  QR, consulta o servidor e recebe uma senha de app. Arquivos usam a tarefa 9.
  *Aceite:* entrar sem digitar senha no Xbox e sair revogando a senha de app.

### Fase 6: nuvem direta

- [ ] **17. Base de contas de nuvem.** Cliente HTTP/JSON, renovação de token, limite de
  requisições (429 com `Retry-After`) e itens por ID em `IRemoteFileSystem`. Tokens só no
  `PasswordVault`. *Aceite:* testes com respostas gravadas cobrem token vencido, 429,
  paginação e link expirado. *Arquivos:* `Platform/Cloud/CloudHttp.*`,
  `Platform/Cloud/OAuth.*`, `tests/`.
- [ ] **18. OneDrive.** Login por código (device code) e Microsoft Graph com
  `Files.Read offline_access`. *Aceite:* conta pessoal entra pelo celular, toca e busca;
  link de download vencido é renovado sem parar a música. **Primeiro serviço direto, por
  ter o login mais simples no console.**
- [ ] **19. Pareamento pelo celular ou PC.** Para serviços sem login por código, um
  ajudante faz o login no navegador e entrega o token ao X-Amp cifrado com um código
  mostrado na TV. Não reutilizar o probe HTTP, que não tem autenticação nem criptografia.
  *Aceite:* token não trafega em texto puro; código expira e serve uma única vez.
- [ ] **20. Dropbox.** PKCE sem segredo no app. *Aceite:* listar, tocar, buscar e renovar.
- [ ] **21. Google Drive.** Ver a restrição abaixo. Cada usuário informa o próprio Client
  ID. *Aceite:* listar Meu Drive e compartilhados, tocar e buscar; Google Docs ocultos.

**Checkpoint D:** decidir pela procura se vale seguir para a fase 7.

### Fase 7: opcionais, um por vez

- [ ] **22. S3 e compatíveis** (MinIO, Backblaze B2, Cloudflare R2): chave de acesso e
  assinatura SigV4, que o libcurl já faz.
- [ ] **23. Box e pCloud**, usando o pareamento da tarefa 19.
- [ ] **24. NFS** com libnfs, se alguém pedir.
- [ ] **25. MEGA**: exige o SDK próprio, por causa da criptografia no cliente. Só após um
  teste de compilação em UWP.

**Fora por enquanto:** Proton Drive (o SDK se declara não pronto para apps de terceiros em
produção) e iCloud Drive (sem API pública conhecida para ler os arquivos do usuário).

## Bibliotecas

Compiladas em 2027-01-02 com o vcpkg do Visual Studio 2022, triplet `x64-uwp`, baseline
`d562259aff9065ea371846ec5d4010be238bc1bb`. O conjunto levou 4 min 43 s do zero. Todas as
DLLs têm a marca AppContainer e somam cerca de 6 MB. **Conexão no Xbox ainda não testada.**

| Biblioteca | Versão | Licença | Uso |
|---|---|---|---|
| libsmb2 | 6.2 (upstream já em 7.0.0) | LGPL-2.1+ | SMB2/3 |
| curl | 8.24.0 | curl | WebDAV, FTP, FTPS, APIs de nuvem, S3 |
| libssh2 | 1.11.1#4 | BSD-3-Clause | SFTP |
| OpenSSL | 3.5.10 | Apache-2.0 | TLS e criptografia do SSH |
| zlib | 1.4 | Zlib | dependência de curl e libssh2 |
| pugixml | 1.16 | MIT | respostas XML do WebDAV e S3 |
| Windows.Data.Json | do Windows | — | JSON das nuvens, já usado no import do X-Files |
| libnfs (opcional) | 8.1.0 | LGPL-2.1+ e outras | NFS; não compilada |
| MEGA SDK (opcional) | a definir | BSD-2-Clause | MEGA; não compilado |

```json
{
  "name": "x-amp",
  "version": "0.0.1",
  "builtin-baseline": "d562259aff9065ea371846ec5d4010be238bc1bb",
  "dependencies": [
    "libsmb2",
    { "name": "curl", "default-features": false, "features": ["openssl"] },
    "libssh2",
    "pugixml"
  ]
}
```

- **libssh2:** a versão 1.11.1 original tem falhas graves, entre elas a CVE-2026-55200,
  explorável por um servidor malicioso. O port `1.11.1#4` aplica as correções; não usar
  o pacote original nem um port mais antigo. Revisar a cada atualização do baseline.
- **libssh** foi descartada: o port declara não suportar UWP nem Xbox.
- **libsmb2:** na tarefa 6, conferir a listagem de compartilhamentos na 6.2 e decidir se
  vale um port próprio da 7.0.0.
- **curl:** restringir em tempo de execução a HTTP, HTTPS, FTP e FTPS; a compilação traz
  outros protocolos. Testar certificados públicos no Xbox com o repositório do Windows
  (`CURLSSLOPT_NATIVE_CA`) e levar um pacote de CAs se não funcionar.
- **Licenças:** incluir todos os textos no pacote. As LGPL ficam como DLL separada.

## Serviços de nuvem: o que a pesquisa mostrou

| Serviço | Login no Xbox | Leitura por partes | Observação |
|---|---|---|---|
| OneDrive | Código no celular | Sim, no link de download | Link expira em minutos; renovar |
| Nextcloud | Login Flow v2 | Via WebDAV | Não precisa de cadastro de app |
| Dropbox | Código exibido no site, ou pareamento | Confirmar na tarefa 20 | 500 usuários em desenvolvimento; após 50, duas semanas para pedir produção |
| Google Drive | Pareamento | Sim, com `Range` | Ver abaixo |
| Box | Pareamento | Sim | Troca do código usa segredo do app |
| pCloud | Código exibido no site, ou pareamento | Confirmar na tarefa 23 | Contas nos EUA ou na Europa usam servidores diferentes |
| S3 e compatíveis | Chave de acesso | Sim | Sem login por navegador |

**Google Drive.** O login por código em TVs só aceita `drive.file` e `drive.appdata`, que
não mostram a biblioteca inteira. Ler tudo exige `drive.readonly`, um escopo restrito:

- exige login em navegador, e o Google proíbe navegador embutido controlado pelo app;
- o Google limita os tipos de app que podem usar escopos restritos, e um player pode não
  se enquadrar. Um Client ID único do X-Amp pode nunca ser aprovado;
- em modo de teste, a autorização vence em 7 dias. Apps pessoais ou com menos de 100
  usuários podem seguir sem verificação, com uma tela de aviso.

Por isso: primeiro rclone (tarefa 15), depois Client ID do próprio usuário (tarefa 21).
O rclone também está aposentando o Client ID compartilhado dele, então o passo de criar
um Client ID vale para os dois caminhos.

## Riscos

| Risco | Impacto | Resposta |
|---|---|---|
| Biblioteca compila, mas não conecta no Xbox | Alto | Tarefa 1 antes de qualquer UI |
| Google muda ou recusa o acesso ao Drive | Alto | rclone primeiro; Client ID do usuário |
| Token de nuvem vaza | Alto | Cofre do Windows, nada em log, pareamento cifrado |
| Nova falha em libssh2, curl ou OpenSSL | Médio | Revisar o baseline do vcpkg a cada release |
| Rede lenta trava áudio ou UI | Alto | Tarefas 2, 4 e 7; medir underruns pelo `/perf` |
| MP4 com índice no fim ou MKV com muitas buscas abre devagar | Médio | Poucas conexões reaproveitadas; medir tempo até o primeiro som |
| Ler metadados de pasta grande sobrecarrega o servidor | Médio | Ler só da faixa tocada ou visível |
| Servidor só aceita SMB1 | Baixo | Não suportar; mensagem clara |

## Testes

- Automáticos: Core e leitura antecipada em `X-Amp.Tests`, sem rede.
- Integração: contêineres Samba, Apache WebDAV, vsftpd e OpenSSH no PC.
- Xbox: cada protocolo com MP3, FLAC e MKV, servidor desligado e senha errada.

## Decisões em aberto

1. SMB será implementado primeiro. Publicar uma versão logo após o checkpoint B, ou
   esperar os demais protocolos?
2. Até a tarefa 13, conexões vêm só do X-Files. Serve, ou o cadastro manual deve vir
   antes do checkpoint B?
3. SFTP com arquivo de chave privada é necessário, ou senha basta?
4. Quais nuvens importam de verdade? A ordem proposta é OneDrive, Dropbox e Google Drive.

## Referências

- Bibliotecas: [libsmb2](https://github.com/sahlberg/libsmb2),
  [curl](https://curl.se/libcurl/), [libssh2](https://libssh2.org/),
  [OpenSSL](https://docs.openssl.org/), [pugixml](https://pugixml.org/),
  [ports do vcpkg](https://github.com/microsoft/vcpkg/tree/master/ports)
- Segurança: [CVE-2026-55200](https://nvd.nist.gov/vuln/detail/CVE-2026-55200)
- Google: [login em TVs](https://developers.google.com/identity/protocols/oauth2/limited-input-device),
  [escopos do Drive](https://developers.google.com/workspace/drive/api/guides/api-specific-auth),
  [download parcial](https://developers.google.com/workspace/drive/api/guides/manage-downloads),
  [modo de teste](https://support.google.com/cloud/answer/15549945),
  [quando não verificar](https://support.google.com/cloud/answer/13464323),
  [políticas OAuth](https://developers.google.com/identity/protocols/oauth2/policies)
- Microsoft: [login por código](https://learn.microsoft.com/en-us/entra/identity-platform/v2-oauth2-device-code),
  [baixar do OneDrive](https://learn.microsoft.com/en-us/graph/api/driveitem-get-content)
- Dropbox: [OAuth](https://developers.dropbox.com/oauth-guide),
  [limites de desenvolvimento](https://www.dropbox.com/developers/reference/developer-guide)
- Nextcloud: [Login Flow](https://docs.nextcloud.com/server/latest/developer_manual/client_apis/LoginFlow/index.html)
- Box: [OAuth](https://developer.box.com/guides/authentication/oauth2/),
  [download](https://developer.box.com/reference/get-files-id-content/)
- pCloud: [autorização](https://docs.pcloud.com/methods/oauth_2.0/authorize.html)
- rclone: [serve webdav](https://rclone.org/commands/rclone_serve_webdav/),
  [Google Drive](https://rclone.org/drive/)
- Proton: [SDK](https://github.com/ProtonDriveApps/sdk) · MEGA: [SDK](https://github.com/meganz/sdk)
