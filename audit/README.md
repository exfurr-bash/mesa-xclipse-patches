# Mesa Xclipse no Termux — revisão de X11 e Wayland

**18 de dezembro de 2026 · Galaxy A55 · Xclipse 530 (TITAN) · AArch64**

Os testes de janela passaram com Softpipe no Xvfb e no Weston. O pânico do kernel continua sem correção validada. As três propostas desta pasta ficam fora de `patches/series`. O instalador do projeto não as aplica.

## O que os registros permitem concluir

O [registro do incidente do Plasma Mobile](https://github.com/exfurr-bash/anland-termux/blob/19ff71b2c8ee591b6a287c1cc8f9922a29072bdf/docs/plasma-mobile-xclipse.md) descreve uma exceção fatal no módulo Samsung SGPU durante uma importação DRM PRIME com KWin ativo. A consulta posterior, somente de leitura, aos registros de reset da Samsung confirmou a falha de paginação no módulo `sgpu` durante a importação. O processo em execução era `kwin_wayland`. O registro não identifica quem produziu o buffer.

A [análise da mitigação no Mesa](mitigacao-sgpu.md) separa o pânico das quedas de aplicativos, explica por que a decisão precisa ocorrer antes da importação e propõe testes sem GPU.

Os logs de KWin e Anland mostram quatro buffers importados e a conclusão de um primeiro quadro com uma fence válida. Não há correlação suficiente para atribuir a falha a esses buffers, ao Mesa ou a uma aplicação específica. Também faltam a origem do DMA-BUF e as versões exatas das bibliotecas carregadas no instante do pânico.

| Observação anterior | Interpretação e próxima verificação |
| --- | --- |
| GLX com RadeonSI TITAN e OpenGL 4.6 funcionou. No mesmo conjunto de registros, EGL/X11 falhou em `eglInitialize`. | O GLX tem uma alternativa local para abrir o dispositivo DRM que o EGL/X11 não usa. Essa diferença é uma hipótese. Confirmar a negociação de extensões antes de considerar mudanças na seleção do dispositivo. |
| O Qt Wayland informou que não encontrou uma EGLConfig. A criação da superfície falhou com `0x3005` e o swap usou uma superfície nula, gerando `0x300d`. | Investigar primeiro a seleção de configuração, a API solicitada e os formatos anunciados. O segundo erro é compatível com a ausência da superfície. |
| Os logs mostram DRM 3.42 e o código continua abaixo do limite 3.54. | Revisar as capacidades exigidas por operação. A versão sozinha não demonstra a causa do pânico. |

## Árvores e integridade

| Árvore local | Revisão | Resultado |
| --- | --- | --- |
| `mesa-upstream` | `fe312635` | Referência 26.3.2. A base da série é `f56d52b2`, indicada em `BASE_COMMIT`. |
| `mesa-unified-drivers` | `a5010bb` | Fonte do porte. A configuração local prioriza Wayland e não inclui GLX. As alterações locais de símbolos TLS e libsync já existiam. |
| `mesa-xclipse-full` | `250a3061` | Porte com X11 e Wayland. Usado para compilar as bibliotecas de teste. |
| `mesa-xclipse-publish` | `e87ee84` | Cópia publicada do código completo. |
| `mesa-xclipse-termux` | `7dd4a49` | Distribuição Termux. |
| `mesa-xclipse-patches` | `c59f3f5` | Os seis patches originais foram aplicados em um índice Git temporário sobre a base indicada. |

As três árvores completas têm o mesmo objeto Git para `HEAD:src` (`5281af83`). A série original acrescenta um arquivo em relação a esse conteúdo, `src/util/u_gralloc/u_gralloc_xclipse_dump.h`. Ele já estava no índice local de `full`, mas falta nos commits de `publish` e `termux`. A inclusão em `radv_android.c` depende de `VK_USE_PLATFORM_ANDROID_KHR`. Sincronizar o cabeçalho antes de compilar essa variante Android.

## Patches propostos

1. [X11 e XFixes](patches/01-x11-xfixes.patch) — Verifica a presença da extensão e a resposta da consulta de versão antes de usar regiões. No caminho alternativo de GLX para Android, exige DRI3, Present e XFixes 2 ou superior. Mantém o comportamento do EGL quanto à escolha de dispositivo.
2. [Wayland por software](patches/02-wayland-swrast.patch) — Limpa a referência ao buffer em caso de falha de alocação. Interrompe a cópia quando o buffer está ausente e propaga falhas até o retorno de `eglSwapBuffers`.
3. [RadeonSI e RADV](patches/03-amd-import-errors.patch) — Interrompe a operação se a obtenção do handle KMS falhar após uma importação. Evita consultar um handle inválido e libera o objeto importado, inclusive em builds com `NDEBUG`.

**Limite importante** — O terceiro patch atua depois da importação. Uma falha dentro do kernel durante a importação pode ocorrer antes de o Mesa receber qualquer retorno. O patch não impede esse pânico. O caminho comum passa por `ac_drm_bo_import` em `src/amd/common/ac_linux_drm.c`. Há também conversão direta por `drmPrimeFDToHandle` no caminho KMS do winsys Gallium. A revisão do fornecedor e a validação da compatibilidade do buffer antes da importação continuam prioritárias. Manter os testes acelerados dessa sessão suspensos no aparelho afetado.

## Resultados reproduzidos por software

| Teste | Resultado |
| --- | --- |
| Wayland com Weston 16.0.2 headless e Pixman | EGL 1.4 e Softpipe passaram nas duas instalações e na biblioteca de teste. |
| X11 com Xvfb 21.1.26 | EGL 1.4 e Softpipe passaram na instalação completa e na biblioteca de teste. |
| GLX com Xvfb | `glxinfo -B` criou contexto Softpipe nas duas versões. |
| Falha simulada de memória compartilhada em Wayland | A biblioteca de teste devolveu `EGL_FALSE` e `EGL_BAD_ALLOC`. Depois de retirar a falha, a mesma janela voltou a renderizar. |
| XFixes com respostas simuladas | Seis casos passaram, incluindo resposta ausente, extensão indisponível e versões 1, 2 e 3. |
| Verificação de aplicação e compilação | Os três patches passaram em `git apply --check` nas três árvores completas. Os dois aplicáveis passaram em `unified`. Foram compilados cinco arquivos C em `full` e três em `unified`. |

Cada sequência EGL verifica seis leituras de pixel após alternar vermelho e verde, seis trocas de buffers e o redimensionamento de 96 × 64 para 120 × 80. A leitura ocorre antes da apresentação. O teste não mede a imagem física, latência, FPS ou estabilidade prolongada. A tentativa inicial com Xwayland 24.1.15 abortou em `dixGetPrivateAddr`. O Weston também encerrou com erro no primeiro ensaio sem assento virtual. Os ensaios finais usaram Xvfb e Weston com assento virtual. Xwayland e Termux:X11 acelerado permanecem sem validação nesta revisão.

O lançador `no-drm.c` instala um filtro seccomp para rejeitar ioctls do tipo DRM e confere o bloqueio com um descritor inválido antes de iniciar a sessão. O primeiro Xwayland tentou sondar dispositivos e recebeu erros de permissão. Na rodada final, com enumeração libdrm desativada no ambiente de teste, o rastreamento de `openat` e `ioctl` não mostrou abertura de nós da GPU nem ioctls DRM identificados em dispositivos. A biblioteca Gallium instalada foi reutilizada. Os objetos AMD alterados passaram apenas por compilação. Nenhum teste executou uma carga RADV ou RadeonSI.

## Como repetir a verificação local

O conjunto usa o layout do porte no Termux AArch64. Requer as quatro árvores de fontes em `$HOME`, as compilações Meson existentes em `mesa-xclipse-full/build-full` e `mesa-unified-drivers/build-wayland`, além dos prefixos `~/opt/mesa-xclipse` e `~/opt/mesa-xclipse-full`. Use apenas árvores e comandos de compilação de confiança. As dependências incluem Bash, Python, Git, Clang/LLVM, Ninja, pkg-config, Wayland protocols e scanner, bibliotecas de desenvolvimento X11/XCB, EGL, GLES, libdrm, Weston, Xvfb, glxinfo, strace e coreutils.

Execute a partir desta pasta, em um caminho curto para os sockets Unix. O teste aceita Xvfb no PATH ou extraído do pacote Termux `xorg-server-xvfb` em `build/xvfb`, preservando a estrutura do prefixo.

```sh
bash build.sh
bash headers.sh
python verify.py
bash run.sh
```

- `build.sh` prepara os utilitários e o cliente EGL. `headers.sh` gera os cabeçalhos Vulkan necessários no build existente de `unified`.
- `verify.py` usa cópias temporárias, os comandos do Meson e objetos existentes. Para o objeto RADV de `unified`, fornece temporariamente `vulkan_wayland.h` e `vk_android_native_buffer.h` de `full`. O primeiro falta na árvore reduzida e a versão original do segundo requer cabeçalhos AOSP ausentes. A compilação desse objeto depende dessa adaptação.
- As bibliotecas EGL e GLX em `build/candidate` são exclusivas para os testes. A biblioteca EGL inclui um mecanismo de simulação de falha. Não instalar essas bibliotecas.
- Use `run.sh` como entrada da sessão isolada. Ele verifica se as bibliotecas esperadas foram abertas e grava os resultados em `result.*`. Os logs brutos, os binários e os dados do aparelho ficam fora do Git.
