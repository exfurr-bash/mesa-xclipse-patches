# Renderização na Xclipse 530 e apresentação por cópia

**19 de dezembro de 2026 · Galaxy A55 · Termux sem root**

A Xclipse 530 renderizou fora da tela com o RadeonSI da [série test.2](https://github.com/exfurr-bash/mesa-xclipse-patches/tree/c03e04956db46d8bf12a0f9b142480462e8eb198). A leitura dos pixels coincidiu integralmente com a referência por software. Os dois testes terminaram sem queda observada. O pânico do SGPU durante importação PRIME permanece [sem correção confirmada](mitigacao-sgpu.md).

## O que foi executado

O rastreamento registrou a abertura de `renderD128`, da biblioteca EGL e do Gallium de `build/series`. O contexto informou RadeonSI TITAN, ACO, OpenGL ES 3.2, Mesa 26.3.0-devel, DRM 3.42 e kernel 6.1.162. Foram usadas as bibliotecas locais de teste da série padrão, recompiladas parcialmente conforme o [procedimento da auditoria](README.md). Nenhum driver foi instalado ou substituído. O acesso root permaneceu desativado.

| Verificação | Resultado |
| --- | --- |
| Primeira execução com pbuffer de 64 × 64 | Compilação e ligação dos shaders, desenho e leitura concluídos. Sete de sete envios `DRM_IOCTL_AMDGPU_CS` retornaram sucesso. |
| Segunda execução com recorte variável | Seis leituras completas com fronteira móvel entre duas cores. Todos os 24.576 pixels RGBA conferiram. O shader de quatro quadrantes também passou. Quinze de quinze envios retornaram sucesso. |
| Comparação de quadros | Os quadros finais das duas execuções foram idênticos. Cada quadro coincidiu nos 16.384 bytes com uma nova renderização Softpipe. |
| X11 em Xvfb | A janela recebeu a cópia via `XPutImage`. A releitura por `XGetImage` confirmou 4.096 de 4.096 pixels RGB. |
| Wayland em Weston headless com Pixman | O cliente conferiu os 4.096 pixels de entrada, converteu para XRGB8888 e entregou por `wl_shm`. Weston confirmou a apresentação com o evento `presented`. Não houve captura da saída física. |
| Compartilhamento DRM | Nenhuma tentativa de conversão PRIME nos dois sentidos, de abertura por nome GEM ou de criação de nome GEM apareceu nos rastreamentos das renderizações. |

**Pendência do driver.** Cada execução registrou dez retornos `EINVAL` em `DRM_IOCTL_AMDGPU_INFO`. O rastreamento não decodificou o campo `query`, portanto não identifica quais informações foram recusadas. O aviso sobre DRM 3.42 abaixo de 3.54 também apareceu. Os envios de comandos e as verificações de imagem passaram apesar desses retornos. A causa das recusas segue em aberto.

## Isolamento e reprodução

O [script de GPU](gpu-check.sh) é separado dos testes por software. Ele requer a preparação descrita em [README.md](README.md), o dispositivo da TITAN acessível ao usuário e o layout de bibliotecas dessa máquina. A execução com `bash gpu-check.sh` usa hardware real e envolve risco residual de falha no kernel. Não executá-la como root.

1. [no-sharing.c](no-sharing.c) recusa execução com UID zero. Antes de abrir a GPU, aplica seccomp ao processo de teste e aos descendentes. Verifica as quatro recusas em descritor inválido. O filtro cobre os comandos DRM indicados na tabela. Um limite de tempo no processo não protege contra travamento do kernel.
2. [copy-render.c](copy-render.c) exige RadeonSI TITAN na compilação de hardware. O teste usa EGL sem servidor de janelas e grava a leitura de pixels em arquivo privado. [check-gpu-trace.py](check-gpu-trace.py) confere as bibliotecas, o dispositivo, os envios e os comandos de compartilhamento.
3. Após encerrar o processo de GPU, [run.sh](run.sh) repete a apresentação por cópia em uma sessão com ioctls DRM bloqueados. Para analisar um quadro já salvo sem novo acesso à GPU, usar `bash run.sh --replay caminho/para/titan.rgba` a partir desta pasta. Os arquivos brutos ficam em `result.*` fora do Git.

Esses resultados não validam DRI3 acelerado, DMA-BUF nativo em Wayland, RADV, KWin, Anland ou estabilidade prolongada. Como o teste de hardware não tentou importar um buffer, a evidência da recusa antecipada no Mesa continua vindo dos testes simulados. Evitar reproduzir o pânico no aparelho.
