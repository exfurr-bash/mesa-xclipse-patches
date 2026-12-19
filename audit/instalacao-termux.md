# Instalação local do Mesa Xclipse no Termux

**19 de dezembro de 2026 · AArch64 · Xclipse 530**

Esta instalação usa a [revisão 6633133](https://github.com/exfurr-bash/mesa-xclipse-patches/tree/6633133f0db0adfd6ac08c347a3384b472a1e8f5) e os nove patches de `patches/series`. Os experimentos de `audit/patches` ficam de fora. As bibliotecas são instaladas em um diretório próprio em `$HOME/opt`. O Android e os arquivos gerenciados pelo `pkg` permanecem intactos.

A [proteção PRIME](mitigacao-sgpu.md) pode impedir a inicialização de programas que dependam de importações de memória externa. A causa do pânico no SGPU continua sem correção confirmada. Não usar o incidente do KWin como teste de instalação.

## Compilação

O ponto de partida é uma cópia limpa da base indicada em `BASE_COMMIT`. O ambiente usado inclui Clang/LLD 21.1.8, Meson 1.12.1, Ninja 1.13.2, Python, pkg-config, libdrm, libglvnd, X11, XCB, Wayland, glslang e android-shmem. A configuração evita baixar subprojetos. O comando pressupõe um ambiente de desenvolvimento já preparado.

Na raiz do código-fonte do Mesa, com a série de patches em `$HOME/mesa-xclipse-patches`, os comandos equivalentes são os seguintes. Usar um prefixo de destino novo para cada revisão.

```bash
(
set -euo pipefail
repo="$HOME/mesa-xclipse-patches"
dest="$HOME/opt/mesa-xclipse-6633133"
test ! -e "$dest" && test ! -L "$dest" || exit 1
git -C "$repo" diff --exit-code 6633133 -- patches/ apply.sh BASE_COMMIT
test -z "$(git status --porcelain)"
git checkout --detach "$(cat "$repo/BASE_COMMIT")"
bash "$repo/apply.sh"
export CC=clang CXX=clang++ LD_LIBRARY_PATH="$PREFIX/lib"
meson setup build-full . --wrap-mode=nodownload \
  --buildtype=release --prefix="$dest" --libdir=lib -Db_ndebug=true \
  -Dplatforms=x11,wayland -Degl-native-platform=x11 \
  -Dgallium-drivers=radeonsi,zink,softpipe -Dvulkan-drivers=amd -Dvulkan-layers= \
  -Dopengl=true -Degl=enabled -Dgbm=enabled -Dglx=dri -Dglvnd=enabled \
  -Dgles1=disabled -Dgles2=enabled -Dllvm=disabled -Dgallium-rusticl=false \
  -Dgallium-va=disabled -Dvideo-codecs= -Dxmlconfig=disabled -Dlmsensors=disabled \
  -Dperfetto=false -Dallow-kcmp=disabled -Dbuild-tests=false \
  -Dvalgrind=disabled -Dlibunwind=disabled \
  '-Dc_link_args=-Wl,--no-as-needed -llog -landroid-shmem' \
  '-Dcpp_link_args=-Wl,--no-as-needed -llog -landroid-shmem'
nice -n 8 ninja -C build-full -j3
meson install --no-rebuild -C build-full
for lib in libEGL_mesa libGLX_mesa; do
    test -f "$dest/lib/$lib.so"
    if [[ ! -e "$dest/lib/$lib.so.0" ]]; then
        ln -s "$lib.so" "$dest/lib/$lib.so.0"
    fi
done
)
```

O sufixo `.so.0` permite que o GLVND encontre EGL e GLX. O arquivo `share/vulkan/icd.d/radeon_icd.aarch64.json` deve indicar a biblioteca `libvulkan_radeon.so` do próprio prefixo. Os módulos `radeonsi_dri.so`, `swrast_dri.so` e `zink_dri.so` devem resolver para o adaptador DRI da instalação.

## Seleção por usuário

Neste aparelho, o Bash e o Zsh já carregavam `~/.config/mesa-xclipse/env.sh` por meio de `~/.profile`, `~/.bashrc` e `~/.zshrc`. O arquivo define os caminhos de bibliotecas, DRI, EGL e Vulkan a partir de `MESA_XCLIPSE_PREFIX`. A troca é feita depois da validação, alterando apenas o valor dessa variável no arquivo.

```bash
export MESA_XCLIPSE_PREFIX="$HOME/opt/mesa-xclipse-6633133"
```

A seleção existente de RadeonSI, GLX Mesa e renderD128 foi preservada. Em outro aparelho, o número do nó de renderização pode mudar. A seleção vale para processos iniciados com o ambiente atualizado. Um aplicativo que já carregou bibliotecas deve ser encerrado e aberto novamente. Aplicativos que definem os próprios caminhos podem continuar carregando outro Mesa.

Para atualizar um terminal aberto e verificar o prefixo ativo, executar em Bash ou Zsh.

```bash
source "$HOME/.config/mesa-xclipse/env.sh"
printf '%s\n' "$MESA_XCLIPSE_PREFIX" "$LIBGL_DRIVERS_PATH" "$VK_DRIVER_FILES"
```

Para reverter, restaurar o arquivo de ambiente salvo antes da troca ou devolver o valor de `MESA_XCLIPSE_PREFIX` ao prefixo anterior, que era `$HOME/opt/mesa-xclipse-full` neste aparelho. Abrir uma sessão nova e verificar os caminhos. Conservar a instalação antiga enquanto houver processos que dependam dela.

## Resultado no aparelho

A compilação limpa com três tarefas simultâneas completou 1.746 etapas em cerca de 14 minutos. Foram emitidos 27 avisos de compilação relativos a declarações obsoletas, inicializadores e conversões de constantes. O Mesa reportou 26.3.0-devel e a revisão da base `f56d52b26b`, pois a série foi aplicada ao índice sem criar um novo commit na árvore do Mesa.

| Verificação com as bibliotecas instaladas | Resultado |
| --- | --- |
| RadeonSI TITAN fora da tela | OpenGL ES 3.2 e ACO. Foram concluídos 15 de 15 envios e conferidos os 24.576 pixels RGBA dos seis recortes. Dez consultas AMDGPU_INFO retornaram EINVAL, como na rodada anterior. |
| Apresentação por cópia | O conteúdo coincidiu com o Softpipe. Xvfb devolveu 4.096 de 4.096 pixels e Weston confirmou a apresentação por wl_shm. |
| EGL e GLX por software | Leitura, trocas e redimensionamento via EGL em Xvfb e Weston. O GLX criou um contexto Softpipe em Xvfb. |
| Vulkan | RADV TITAN 1.4.358. A consulta de propriedades de buffers externos indicou exportação disponível e importação desativada para OPAQUE_FD e DMA_BUF. Não houve criação de dispositivo lógico ou renderização Vulkan nesse teste. |
| Terminais novos | Bash e Zsh interativos, com e sem login, receberam os caminhos esperados. Nas sessões de login, os mapas de memória confirmaram o carregamento de EGL Mesa, GLX Mesa, GBM, Gallium e RADV no prefixo novo. |

Os testes usaram cópias locais dos [utilitários de auditoria](README.md) adaptadas ao prefixo instalado. A [renderização fora da tela](gpu-titan.md) e a consulta de Vulkan usaram o filtro de compartilhamento. A sessão de apresentação usou bloqueio de ioctls DRM. Esses filtros se aplicam aos processos de teste. A proteção do patch 0007 faz parte das bibliotecas instaladas. O teste não valida a apresentação acelerada por DMA-BUF nem a estabilidade prolongada do kernel.
