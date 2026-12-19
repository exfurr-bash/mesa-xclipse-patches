# Até onde o Mesa pode evitar o pânico do SGPU?

**Estado em 18 de dezembro de 2026 · Xclipse 530 (TITAN) · Kernel 6.1.162**

O Mesa pode impedir uma importação de buffer que passe por ele, desde que decida recusá-la **antes de chamar o driver**. Isso pode evitar a falha nesse caminho. O compositor, o backend de exibição e outras bibliotecas também podem importar buffers diretamente. A correção da falha no SGPU depende do fornecedor do kernel.

A política descrita abaixo é uma proposta. Nenhuma versão acelerada foi validada como segura no aparelho afetado.

## Evidências da sessão

Uma segunda análise, com acesso somente de leitura aos registros de reset da Samsung e aos relatórios de falhas do Android, confirmou uma exceção fatal no módulo `sgpu`. O kernel registrou uma falha de paginação em `amdgpu_gem_prime_import` durante uma operação DRM PRIME no contexto de `kwin_wayland`. O histórico de reset e o resumo do kernel concordam sobre a função em execução.

Esse dado identifica o local da falha no kernel. Ainda faltam a origem do DMA-BUF, a biblioteca que solicitou a importação e as características do buffer nesse instante. Não há evidência suficiente para identificar qual dos buffers vistos nos logs do Anland estava envolvido, nem para atribuir o problema a um acesso incorreto de um shader à memória da GPU.

### Eventos distintos no mesmo dia

Os horários abaixo são locais, em UTC−5. O horário do registro de inicialização é posterior ao pânico.

| Horário | O que o registro mostra |
| --- | --- |
| 18h26 | O Plasma Shell recebeu `SIGABRT`. O processo tinha GLX e Gallium 26.3.0-devel do porte Xclipse carregados. |
| 18h29 | A Samsung registrou a inicialização após o pânico no SGPU. A versão do Mesa usada pelo KWin no instante da falha permanece desconhecida. |
| 19h52 | Outra instância de KWin recebeu `SIGABRT`. A pilha inclui libepoxy e o processo tinha Gallium 26.3.2 do sistema carregado. |
| 19h57 | KWin recebeu `SIGSEGV`. O primeiro quadro da pilha aponta para o plugin de troca de tarefas do Plasma Mobile. O processo tinha EGL e Gallium 26.3.2 do sistema carregados. |

Uma biblioteca carregada no processo não comprova que ela causou a queda. Ao comparar sessões, registrar separadamente as bibliotecas do cliente e do compositor. Os relatórios brutos e os identificadores de processos ficam fora do repositório.

## Onde uma proteção pode funcionar

O [DRM PRIME no Linux 6.1](https://docs.kernel.org/6.1/gpu/drm-mm.html#prime-buffer-sharing) permite compartilhar buffers por descritores DMA-BUF. A conversão do descritor em um identificador local pode acionar a importação pelo driver do dispositivo. Se o kernel falhar durante a chamada, o processo não recebe um erro para tratar.

| Componente | Ponto a revisar | Decisão proposta |
| --- | --- | --- |
| AMD comum | `src/amd/common/ac_linux_drm.c`, função `ac_drm_bo_import` | Centralizar a decisão sobre importações externas antes de encaminhá-las à libdrm. |
| RadeonSI e Gallium | `src/gallium/winsys/amdgpu/drm/amdgpu_bo.c` | Cobrir também a conversão direta por `drmPrimeFDToHandle` no caminho KMS. Uma proteção só na função comum deixaria esse caso de fora. |
| RADV | `src/amd/vulkan/winsys/amdgpu/radv_amdgpu_bo.c` | Aplicar a mesma decisão à criação de buffers e às consultas de propriedades que importam um descritor internamente. |
| EGL e apresentação | `src/egl/drivers/dri2/platform_wayland.c` e `platform_x11_dri3.c` | Negociar um caminho compatível antes de criar a superfície. Informar a falha ao cliente se o compartilhamento solicitado for indispensável. |
| KWin e Anland | Fronteira entre compositor e backend de exibição | Verificar separadamente as importações que não passam pelo Mesa. |

O [patch de tratamento de erros AMD](patches/03-amd-import-errors.patch) trata a falha na obtenção de um identificador KMS **depois** da importação. Ajuda a liberar recursos e a evitar o uso de um identificador inválido. Não protege a chamada na qual o kernel entrou em pânico.

## Política conservadora proposta

1. **Limitar o escopo.** Identificar o dispositivo e o driver afetados. Evitar alterar o comportamento de todas as GPUs AMD com base apenas na versão DRM.
2. **Recusar o que não foi validado.** Enquanto faltar uma combinação comprovadamente compatível, bloquear importações externas no modo conservador. Formato, modificador, dimensões e planos coerentes são verificações úteis, mas insuficientes para provar que o SGPU aceitará o buffer. Evitar importar um buffer apenas para descobrir se ele é compatível.
3. **Escolher a apresentação antes de renderizar.** No Wayland, considerar `wl_shm` entre cliente e compositor. No X11, usar apresentação por software quando disponível. A cópia pode aumentar o uso de CPU e a latência. O compositor ainda pode usar a GPU na saída para o Android.
4. **Preservar o contrato da API.** Se a aplicação exige memória externa compartilhada, devolver um erro compatível com a API. Uma cópia privada não preserva automaticamente o compartilhamento nem a sincronização. A combinação de renderização local acelerada com cópia por CPU ainda precisa de avaliação.
5. **Registrar a decisão.** Em diagnóstico local, guardar componente, versão, tipo de operação e motivo da recusa. Evitar conteúdo de buffers, endereços, descritores numéricos e identificadores pessoais.

## Como avaliar a proposta sem usar a GPU

A [verificação existente](README.md) cobre janelas, leitura de pixels, trocas de buffers, redimensionamento, simulação de falha de alocação e negociação de XFixes. Ela não testa uma política de bloqueio de importações.

| Teste ainda necessário | Critério de aprovação |
| --- | --- |
| Substituir as chamadas de importação por funções simuladas com contadores | Para toda entrada recusada, nenhuma chamada chega à função de importação, inclusive em consultas RADV e conversões KMS. |
| Simular erros e repetir a criação e destruição de recursos | Cada caminho devolve o erro esperado, preserva a propriedade dos descritores e libera as referências que adquiriu. |
| Simular seleção de dispositivo | A política afeta somente a configuração pretendida. Os demais dispositivos mantêm o comportamento anterior. |
| Testar apresentação por software com compositor e cliente isolados | Os quadros e o redimensionamento continuam corretos. O rastreamento confirma que nenhuma chamada DRM real foi necessária. |

Manter a reprodução acelerada suspensa no aparelho afetado. Antes de retomar testes com hardware, obter revisão do fornecedor para a falha do SGPU e verificar separadamente os caminhos do compositor e do backend de exibição.
