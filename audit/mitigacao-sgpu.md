# Até onde o Mesa pode evitar o pânico do SGPU?

**Estado em 19 de dezembro de 2026 · Xclipse 530 (TITAN) · Kernel 6.1.162**

O Mesa pode impedir uma importação de buffer que passe por ele, desde que decida recusá-la **antes de chamar o driver**. Isso pode evitar a falha nesse caminho. O compositor, o backend de exibição e outras bibliotecas também podem importar buffers diretamente. A correção da falha no SGPU depende do fornecedor do kernel.

A tag `xclipse-x11-wayland-test.2` aplica a proteção por padrão. A execução acelerada no aparelho afetado continua sem validação de segurança.

## Evidências da sessão

Uma segunda análise, com acesso somente de leitura aos registros de reset da Samsung e aos relatórios de falhas do Android, confirmou uma exceção fatal no módulo `sgpu`. O kernel registrou uma falha de paginação em `amdgpu_gem_prime_import` durante uma operação DRM PRIME no contexto de `kwin_wayland`. O histórico de reset e o resumo do kernel concordam sobre a função em execução.

Esse dado identifica o local da falha no kernel. Ainda faltam a origem do DMA-BUF, a biblioteca que solicitou a importação e as características do buffer nesse instante. Não há evidência suficiente para identificar qual dos buffers vistos nos logs do Anland estava envolvido, nem para atribuir o problema a um acesso incorreto de um shader à memória da GPU.

### Eventos de 18 de dezembro de 2026

Os horários abaixo são locais, em UTC−5. O horário do registro de inicialização é posterior ao pânico.

| Horário | O que o registro mostra |
| --- | --- |
| 18h26 | O Plasma Shell recebeu `SIGABRT`. O processo tinha GLX e Gallium 26.3.0-devel do porte Xclipse carregados. |
| 18h29 | A Samsung registrou a inicialização após o pânico no SGPU. A versão do Mesa usada pelo KWin no instante da falha permanece desconhecida. |
| 19h52 | Outra instância de KWin recebeu `SIGABRT`. A pilha inclui libepoxy e o processo tinha Gallium 26.3.2 do sistema carregado. |
| 19h57 | KWin recebeu `SIGSEGV`. O primeiro quadro da pilha aponta para o plugin de troca de tarefas do Plasma Mobile. O processo tinha EGL e Gallium 26.3.2 do sistema carregados. |

Uma biblioteca carregada no processo não comprova que ela causou a queda. Ao comparar sessões, registrar separadamente as bibliotecas do cliente e do compositor. Os relatórios brutos e os identificadores de processos ficam fora do repositório.

## O que mudou na test.2

No [DRM PRIME do Linux 6.1](https://docs.kernel.org/6.1/gpu/drm-mm.html#prime-buffer-sharing), converter um descritor DMA-BUF em um identificador local pode acionar a importação pelo driver. Se o kernel falhar dentro da chamada, o Mesa não recebe um erro para tratar. Por isso, o [patch 0007](../patches/0007-xclipse-prime-guard.patch) decide antes de chamar a libdrm. Ele não faz uma importação de teste.

A camada AMD bloqueia a operação quando identifica `AC_XCLIPSE_530`, `AC_XCLIPSE_UNKNOWN` ou uma plataforma Android correspondente. A verificação da plataforma aceita `s5e8845` em `ro.soc.model` ou `ro.hardware`, ou `erd8845` em `ro.board.platform`. Esses valores também ativam a proteção em caminhos genéricos sem acesso ao modelo AMD. Essa decisão afeta todos os dispositivos usados nesses caminhos na plataforma correspondente. Se as propriedades faltarem ou forem diferentes, os caminhos genéricos ficam sem essa cobertura.

| Caminho | Comportamento na série padrão |
| --- | --- |
| AMD comum | `ac_drm_bo_import` zera a saída e retorna `-EOPNOTSUPP` para importações por FD ou nome GEM. Preserva o descritor recebido. |
| Gallium e RadeonSI | Recusa importar, exportar por nome GEM ou converter para KMS entre descritores diferentes. Permite reutilizar o handle KMS no mesmo descritor. Retira a capacidade de importar DMA-BUF. |
| RADV | Recusa a criação por FD e a consulta que importava o FD para obter propriedades. Ajusta os recursos anunciados para buffers e imagens, inclusive AHB. Mantém separada a memória do host. |
| KMS por software, renderonly, Zink e apresentação direta Vulkan | Antecipa a falha antes das conversões diretas de FD para handle nos pontos alterados, conforme as propriedades Android. |
| EGL/X11 e DRI3 | [0008](../patches/0008-egl-x11-pixmap-errors.patch) libera os descritores em falhas anteriores à entrega ao loader e recusa imagens nulas. [0009](../patches/0009-dri3-fd-validation.patch) exige um FD no caminho simples e de um a quatro no múltiplo, com espaço para strides e offsets. |

O [patch opcional 03](patches/03-amd-import-errors.patch) ainda trata falhas na conversão KMS **após** uma importação permitida. Esse tratamento só funciona quando o kernel devolve o controle ao processo.

## Evidência nova e limites

- O registro local de EGL sem superfície mostra RadeonSI TITAN e OpenGL ES 3.2. Não identifica de forma suficiente os patches em execução. Não exercita a apresentação de uma janela nem a importação que falhou no KWin.
- A revisão local `test3-v6` combinou 0007, o patch de XFixes, 0008 v5 e 0009. O registro mostra janelas com Softpipe. Na test.2, as correções de pixmap e descritores entram na série padrão. A seleção local de dispositivo EGL foi separada no [opcional 04](patches/04-egl-x11-local-render.patch), que depende de 01. Ela só foi verificada com chamadas simuladas.
- No [código do Termux:X11 examinado](https://github.com/termux/termux-x11/blob/707567901d8412f68eacef384b918fcb609d7dc8/lorie/src/main/cpp/lorie/xserver/InitOutput.c#L1350-L1432), a tabela DRI3 registra a recepção de pixmaps, não oferece uma função de abertura de dispositivo e usa `FalseNoop` para a saída de FDs de pixmap. A recepção rejeita mais de um FD. Anunciar DRI3, por si só, não confirma compatibilidade com o caminho de EGL. A versão instalada pode diferir.
- O teste de cópia com Softpipe produziu o mesmo RGBA de 64 × 64 do arquivo local identificado como quadro de GPU. Após `XPutImage` e `XGetImage` em Xvfb, os 4.096 pixels RGB estavam corretos. Esse ensaio verifica a cópia explícita. O Mesa não passa automaticamente a copiar a apresentação por CPU.
- Na retomada, o `su` do Termux não localizou um executável de root. A confirmação do pânico vem da leitura anterior. Não foi possível atualizar os registros protegidos nessa etapa.

## Teste complementar da GPU

Em 19 de dezembro, duas execuções sem root confirmaram a renderização local por RadeonSI com a série padrão. A [rodada com a TITAN](gpu-titan.md) usou outro filtro para proibir as operações de compartilhamento PRIME e os nomes GEM durante a renderização. O rastreamento não registrou tentativa dessas operações. As janelas receberam uma cópia dos pixels em uma sessão separada. O risco de importação pelo KWin continua em aberto.

## Como interpretar os testes

Os [testes isolados](README.md) exercitam as funções alteradas com contadores, descritores locais e chamadas simuladas. As recusas AMD não chegaram à função de importação da libdrm. Nos casos X11, o destinatário fecha os descritores recebidos exatamente uma vez. Os testes de janela usam Softpipe com bloqueio de ioctls DRM. O rastreamento não mostrou abertura de dispositivo da GPU. Esses resultados têm escopo limitado aos casos exercitados.

Um aplicativo que exige memória externa pode falhar ao abrir ou apresentar uma janela. Uma cópia não preserva automaticamente o compartilhamento ou a sincronização. A exportação ainda permitida pode levar outro processo a importar o buffer. KWin, Anland, o servidor X, outras versões do Mesa e bibliotecas externas podem chamar o driver diretamente. A proteção também não cobre outras causas de pânico.

Manter suspensa a reprodução acelerada do incidente no aparelho afetado. A próxima investigação deve identificar a biblioteca que fez a importação no compositor, revisar a fronteira com o backend Android e obter do fornecedor a correção do SGPU.
