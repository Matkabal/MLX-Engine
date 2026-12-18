# Modelo obrigatório de handoff T8

Não criar handoffs para tarefas ainda não executadas. Ao concluir uma subtarefa, o Agente Livre cria `handoffs/T8-XX.md` contendo: identificação e estado; baseline/commit; arquivos alterados; defeito reproduzido; correção e decisões técnicas; requisitos/aceites atendidos; testes adicionados/executados (comandos, CWD, saída e exit code); evidências; limitações; riscos residuais; problemas descobertos; pendências; impacto nas tarefas posteriores; recomendação de aceite.

O handoff separa fatos **DIRECT**, conclusões **INFERRED** e gates **BLOCKED/UNVERIFIED**. Não declara implementação por inspeção, não registra evidência de outra tentativa como própria e não inicia a próxima subtarefa.
