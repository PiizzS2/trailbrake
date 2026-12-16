# Trailbrake

Drivers de force feedback e um painel de controlo para volantes de corrida no Linux, num só instalador.

*[English](README.md)*

![Página inicial](docs/home.png)

## O que faz

- **Ligar e conduzir.** Os volantes que arrancam como um comando de Xbox (TMX, TX, TS-XW, G920 e outros) passam sozinhos ao modo completo. Não há comandos para correr.
- **Ajustes** de ângulo, força e centragem, e a força de cada efeito quando o driver deixa, com um botão para testar cada um.
- **Pedais** ligados ao volante ou com USB próprio, incluindo load cell. Pisas uma vez e essa força passa a valer 100%. A calibração fica nos limites dos eixos no kernel, por isso vale em todos os jogos.
- **Um perfil por jogo da Steam**, que muda quando o jogo abre.
- **Português e inglês**, conforme a língua do sistema.

## Que volantes

O Trailbrake tem driver próprio para o TMX e o T150. Para os outros usa drivers que já existiam, feitos por [outras pessoas](README.md#credits), e instala o certo quando o pedes no painel. A lista completa está no [README em inglês](README.md#which-wheels).

Até agora só foi experimentado a sério num **TMX Pro**. Se tens outro volante, [conta como correu](../../issues/new/choose), em português ou inglês: é a maior ajuda que podes dar.

## Instalar

Serve em Arch (e EndeavourOS, CachyOS, Manjaro), Debian, Ubuntu, Mint, Fedora e openSUSE, com kernel 6.1 ou mais recente. Não serve em sistemas com `/usr` fixo, como SteamOS, Bazzite, Silverblue ou NixOS.

Descarrega o `trailbrake-<versão>.run` em [Releases](../../releases) e corre-o, sem `sudo`:

```bash
bash trailbrake-1.5.0.run
```

Para desinstalar: `bash trailbrake-1.5.0.run --remove`

**Secure Boot:** desliga-o ou regista a chave do DKMS; senão o kernel recusa os drivers.

## Quando algo falha

1. Abre **Sistema** e carrega em **Reparar driver**.
2. Se continuar, carrega em **Copiar diagnóstico** e cola o resultado numa [mensagem nova](../../issues/new/choose).

## Licença

GPL-2.0, ver [LICENSE](LICENSE). O `drivers/hid-tmff2` é GPL-3.0 e a letra é OFL. O Trailbrake não tem ligação a nenhuma marca de volantes.
