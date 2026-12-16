<p align="center"><img src="docs/banner.png" alt="Trailbrake: drivers de force feedback e painel de controlo para volantes no Linux"></p>

<p align="center"><a href="README.md">English</a> · <b>Português</b></p>

Force feedback, ângulo, pedais e um perfil para cada jogo, com um só instalador e uma só janela. Confirmado num Thrustmaster TMX Pro real; os outros volantes esperam por quem os experimente.

<p align="center"><img src="docs/demo.gif" alt="O painel a acompanhar uma curva: o volante roda e as barras dos pedais mexem" width="900"></p>

O nome vem de *trail braking*: ir aliviando o travão enquanto se entra na curva. É a curva que está na imagem do topo.

## O que faz

- **O volante arranca sozinho.** Os que começam como um comando de Xbox (TMX, TX, TS-XW, G920 e outros) passam ao modo completo sem comandos para correr.
- **Ajustes** de ângulo, força e centragem, e a força de cada efeito quando o driver deixa, com um botão para testar cada um.
- **Pedais** ligados ao volante ou com USB próprio, incluindo load cell. Pisas uma vez, com a força com que travas, e essa passa a valer 100% em todos os jogos.
- **Um perfil por jogo da Steam**, que muda quando o jogo abre.
- **Em inglês e português.** Abre em inglês; muda-se em **System → Language**.

<p align="center"><img src="docs/pedals.pt.png" alt="Página Pedais, com um travão load cell T-LCM" width="820"></p>

<sub>As imagens mostram o painel verdadeiro com um volante simulado.</sub>

## Que volantes

O Trailbrake tem driver próprio para o TMX e o T150. Para os outros usa drivers que já existiam, feitos por [outras pessoas](README.md#credits), e instala o certo quando o pedes no painel. A lista completa está no [README em inglês](README.md#which-wheels).

Até agora só foi experimentado a sério num **TMX Pro**. Se tens outro volante, [conta como correu](../../issues/new/choose), em português ou inglês: é a maior ajuda que podes dar.

## Instalar

Serve em Arch (e EndeavourOS, CachyOS, Manjaro), Debian, Ubuntu, Mint, Fedora e openSUSE, com kernel 6.1 ou mais recente. Não serve em sistemas com `/usr` fixo, como SteamOS, Bazzite, Silverblue ou NixOS.

Até agora foi usado em EndeavourOS e testado em Ubuntu 26.04. Os pacotes de Fedora e openSUSE têm os mesmos ficheiros, mas ainda ninguém os experimentou.

**[Descarrega o trailbrake-1.5.2.run](https://github.com/PiizzS2/trailbrake/raw/download/trailbrake-1.5.2.run)** e corre-o, sem `sudo`. Ou faz as duas coisas no terminal:

```bash
curl -LO https://github.com/PiizzS2/trailbrake/raw/download/trailbrake-1.5.2.run
bash trailbrake-1.5.2.run
```

Com `--pt` no fim, o instalador fala português. Para desinstalar: `bash trailbrake-1.5.2.run --remove`

**Secure Boot:** desliga-o ou regista a chave do DKMS; senão o kernel recusa os drivers.

## Quando algo falha

1. Abre **System** e carrega em **Repair driver**.
2. Se continuar, carrega em **Copy diagnostics** e cola o resultado numa [mensagem nova](../../issues/new/choose).

## Apoiar

O Trailbrake é gratuito. Se te poupou trabalho, podes [oferecer-me um café no Ko-fi](https://ko-fi.com/piizz).

O teu volante pode estar a usar um driver feito por outra pessoa. Os projetos delas estão nos [créditos](README.md#credits) e também merecem apoio.

## Licença

GPL-2.0, ver [LICENSE](LICENSE). O `drivers/hid-tmff2` é GPL-3.0 e a letra é OFL. O Trailbrake não tem ligação a nenhuma marca de volantes.
