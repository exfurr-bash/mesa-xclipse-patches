# Mesa Xclipse no Termux — revisão de X11 e Wayland

**18 e 19 de dezembro de 2026 · Galaxy A55 · Xclipse 530 (TITAN) · AArch64**

Os testes de janela passaram com Softpipe no Xvfb e no Weston. O pânico do kernel continua sem correção validada. Na versão `test.2`, a série padrão inclui a [proteção de importação PRIME](../patches/0007-xclipse-prime-guard.patch). Os patches [0008](../patches/0008-egl-x11-pixmap-errors.patch) e [0009](../patches/0009-dri3-fd-validation.patch) tratam erros de pixmaps EGL e validam respostas DRI3. Os quatro patches de `audit/patches` são opcionais.

## Rodada com GPU em 19 de dezembro

A [verificação da TITAN sem root](gpu-titan.md) usou o RadeonSI da série padrão para renderizar fora da tela. Uma sessão separada apresentou uma cópia dos pixels em Xvfb e Weston. O teste com GPU fica fora de `run.sh`. Os resultados por software abaixo descrevem a sessão isolada.

## O que os registros permitem concluir

O [registro do incidente do Plasma Mobile](https://github.com/exfurr-bash/anland-termux/blob/19ff71b2c8ee591b6a287c1cc8f9922a29072bdf/docs/plasma-mobile-xclipse.md) descreve uma exceção fatal no módulo Samsung SGPU durante uma importação DRM PRIME com KWin ativo. A consulta posterior, somente de leitura, aos registros de reset da Samsung confirmou a falha de paginação no módulo `sgpu` durante a importação. O processo em execução era `kwin_wayland`. O registro não identifica quem produziu o buffer.

A [análise da mitigação no Mesa](mitigacao-sgpu.md) separa o pânico das quedas de aplicativos, explica por que a decisão precisa ocorrer antes da importação e detalha o que foi verificado sem usar a GPU.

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
| `mesa-xclipse-patches` | `c59f3f5` | A revisão original tinha seis patches. A série de teste acrescenta 0007 a 0009 sobre a mesma base. |

As três árvores completas têm o mesmo objeto Git para `HEAD:src` (`5281af83`). A série original de seis patches acrescenta um arquivo em relação a esse conteúdo, `src/util/u_gralloc/u_gralloc_xclipse_dump.h`. Ele já estava no índice local de `full`, mas falta nos commits de `publish` e `termux`. A inclusão em `radv_android.c` depende de `VK_USE_PLATFORM_ANDROID_KHR`. Sincronizar o cabeçalho antes de compilar essa variante Android.

## Patches opcionais

Os arquivos desta seção ficam fora de `patches/series`. A variante de teste `guarded` inclui os quatro na ordem abaixo.

1. [X11 e XFixes](patches/01-x11-xfixes.patch) — Verifica a presença da extensão e a resposta da consulta de versão antes de usar regiões. No caminho alternativo de GLX para Android, exige DRI3, Present e XFixes 2 ou superior. Mantém o comportamento do EGL quanto à escolha de dispositivo.
2. [Wayland por software](patches/02-wayland-swrast.patch) — Limpa a referência ao buffer em caso de falha de alocação. Interrompe a cópia quando o buffer está ausente e propaga falhas até o retorno de `eglSwapBuffers`.
3. [RadeonSI e RADV](patches/03-amd-import-errors.patch) — Interrompe a operação se a obtenção do handle KMS falhar após uma importação. Evita consultar um handle inválido e libera o objeto importado, inclusive em builds com `NDEBUG`.
4. [Seleção local de dispositivo no EGL/X11](patches/04-egl-x11-local-render.patch) — Depende do patch 01. No Android, se a abertura pelo servidor falhar, exige conexão ativa, DRI3, Present, XFixes 2 e um dispositivo de renderização indicado em `MESA_XCLIPSE_DRM_DEVICE`. Não tenta essa alternativa em modo software. Este experimento não comprova que o servidor aceite compartilhar buffers com o dispositivo.

**Limite importante** — O terceiro patch atua depois da importação. Uma falha dentro do kernel durante a importação pode ocorrer antes de o Mesa receber qualquer retorno. O patch não impede esse pânico. O caminho comum passa por `ac_drm_bo_import` em `src/amd/common/ac_linux_drm.c`. Há também conversão direta por `drmPrimeFDToHandle` no caminho KMS do winsys Gallium. A revisão do fornecedor e a validação da compatibilidade do buffer antes da importação continuam prioritárias. Manter suspensa a reprodução do incidente com compartilhamento PRIME no aparelho afetado.

## Resultados reproduzidos por software

| Teste | Resultado |
| --- | --- |
| Wayland com Weston 16.0.2 headless e Pixman | EGL 1.4 e Softpipe passaram nas duas instalações de referência, na série padrão e na variante com opcionais. |
| X11 com Xvfb 21.1.26 | EGL 1.4 e GLX via `glxinfo -B` passaram com Softpipe em `full` e nas duas variantes. |
| Cópia X11 | Um shader GLES 2 produziu quatro quadrantes. Todos os 4.096 pixels RGB conferiram na releitura da janela. A leitura RGBA também coincidiu byte a byte com o quadro local pré-existente. |
| Falha simulada de memória compartilhada em Wayland | Com os opcionais, a biblioteca devolveu `EGL_FALSE` e `EGL_BAD_ALLOC`. Depois de retirar a falha, a mesma janela voltou a renderizar. |
| Respostas X11 simuladas | Passaram 10 casos de propriedade de descritores EGL e 23 de DRI3 em cada variante. Os opcionais passaram também em seis casos de XFixes e 15 de seleção de dispositivo EGL. |
| Aplicação e compilação | Nas três árvores completas, 0007 a 0009 e os quatro opcionais passaram na verificação de aplicação. Em `full`, foram compilados 11 arquivos C para a série padrão e 14 com os opcionais. Em `unified`, 0007, 02 e 03 passaram e foram compilados 10 arquivos C. |
| Instalação em cópia descartável | Os nove patches foram aplicados em ordem. A segunda execução foi recusada sem alterar o índice. |
| Importação AMD simulada | Em cada compilação, 12 recusas antes da libdrm e seis controles com uma chamada simulada por controle. Os descritores de entrada permaneceram abertos. |
| Funções de Gallium e RADV | Recusa por FD e nome GEM, conversão KMS entre descritores, reutilização no mesmo descritor, erro Vulkan, consulta de flags e capacidades de buffers externos passaram em `full`. |

Cada sequência de janela EGL verifica seis leituras de pixel após alternar vermelho e verde, seis trocas de buffers e o redimensionamento de 96 × 64 para 120 × 80. Nessas sequências a leitura ocorre antes da apresentação. O teste de cópia X11 é separado. O teste não mede a imagem física, latência, FPS ou estabilidade prolongada. A tentativa inicial com Xwayland 24.1.15 abortou em `dixGetPrivateAddr`. O Weston também encerrou com erro no primeiro ensaio sem assento virtual. Os ensaios finais usaram Xvfb e Weston com assento virtual. Xwayland e Termux:X11 acelerado permanecem sem validação nesta revisão.

O lançador `no-drm.c` instala um filtro seccomp para rejeitar ioctls do tipo DRM e confere o bloqueio com um descritor inválido antes de iniciar a sessão. O primeiro Xwayland tentou sondar dispositivos e recebeu erros de permissão. Na rodada final, com enumeração libdrm desativada no ambiente de teste, o rastreamento de `openat` e `ioctl` não mostrou abertura de nós da GPU nem ioctls DRM identificados em dispositivos. Foram geradas cópias locais de Gallium, RADV, EGL e GLX com os objetos alterados. O teste comparou as instalações de referência com a série padrão e com a variante que inclui os quatro opcionais. A abertura das bibliotecas Gallium, EGL e GLX das duas variantes foi verificada no rastreamento. Os testes desta rodada foram executados sem acesso à GPU.

## Como repetir a verificação local

O conjunto usa o layout do porte no Termux AArch64. Requer as quatro árvores de fontes em `$HOME`, as compilações Meson existentes em `mesa-xclipse-full/build-full` e `mesa-unified-drivers/build-wayland`, além dos prefixos `~/opt/mesa-xclipse` e `~/opt/mesa-xclipse-full`. As árvores completas devem estar no estado dos seis patches originais, antes de 0007 a 0009. Use apenas árvores e comandos de compilação de confiança. As dependências incluem Bash, Python, Git, Clang/LLVM, Ninja, pkg-config, Wayland protocols e scanner, bibliotecas de desenvolvimento X11/XCB, EGL, GLES, libdrm, Weston, Xvfb, glxinfo, strace e coreutils.

Execute a partir desta pasta, em um caminho curto para os sockets Unix. O teste aceita Xvfb no PATH ou extraído do pacote Termux `xorg-server-xvfb` em `build/xvfb`, preservando a estrutura do prefixo.

```sh
bash check-series.sh
bash build.sh
bash headers.sh
python verify.py
bash run.sh
```

- `check-series.sh` usa um clone local temporário de `mesa-xclipse-full` e valida a aplicação a partir de `BASE_COMMIT`. As árvores do usuário ficam intactas.
- `build.sh` prepara os utilitários e o cliente EGL. `headers.sh` gera os cabeçalhos Vulkan necessários no build existente de `unified`.
- `verify.py` usa cópias temporárias, os comandos do Meson e objetos existentes. Nos arquivos de `unified` que usam Vulkan, fornece temporariamente `vulkan_wayland.h` e `vk_android_native_buffer.h` de `full`. O primeiro falta na árvore reduzida e a versão original do segundo requer cabeçalhos AOSP ausentes. O arquivo de apresentação direta de `unified` também requer a adaptação de pthread do patch 0004. Essas adaptações ocorrem nas cópias de teste.
- As bibliotecas Gallium, RADV, EGL e GLX em `build/series` e `build/guarded` são exclusivas para os testes. A biblioteca EGL de `guarded` inclui um mecanismo de simulação de falha. Não instalar essas bibliotecas.
- Os testes de EGL e DRI3 extraem as funções das cópias corrigidas durante `verify.py`. Os cabeçalhos gerados não ficam no repositório. O teste de cópia verifica as cores pela releitura da janela X11 e solicita confirmação de apresentação no Weston via `wp_presentation`. Se existir `tests/test4-copy/frame-gpu.rgba`, também compara o arquivo local com a nova leitura do Softpipe.
- Use `run.sh` como entrada da sessão isolada. A opção `--replay arquivo.rgba` aceita o quadro de 64 × 64 gerado pelo teste da TITAN e exige igualdade com uma nova leitura do Softpipe antes da cópia. Ele verifica se as bibliotecas esperadas foram abertas e grava os resultados em `result.*`. Os logs brutos, os binários e os dados do aparelho ficam fora do Git.
