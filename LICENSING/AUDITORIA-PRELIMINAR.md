# Auditoria de distribuição — Goat Launcher

Atualizado em 2026-12-02. Este arquivo descreve o estado técnico do projeto e não é parecer jurídico.

## Código e dependências

O código original está sob GNU GPL versão 3. O programa usa Qt 6.12.0 dinamicamente. Textos de licença, fontes Qt, SBOMs e avisos MinGW ficam em `LICENSING/`; mantenha-os ao distribuir o aplicativo e cumpra os termos aplicáveis.

## Minecraft e conteúdo de usuário

O launcher lê a lista oficial de versões do manifesto Mojang e prepara a instância selecionada. Não consulta a API do Modrinth nem baixa mods, shaders ou resource packs. Cada instância mantém suas pastas locais `mods/`, `resourcepacks/` e `shaderpacks/`. A pessoa usuária é responsável por escolher arquivos compatíveis e observar os direitos e licenças de cada projeto.

## Recursos visuais

Os recursos visuais da interface ficam em `recurses/photo/`. Confirme a origem e a permissão de redistribuição de imagens de terceiros antes de publicar instaladores.
