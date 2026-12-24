#include "words.h"

#include "sessions.h"

#include <pogue_overlay.h>

#include <cctype>
#include <cstdlib>
#include <cstring>

namespace pogue {

namespace {

struct Words
{
  const char *language, *lost_host, *cant_join;
};

const Words WORDS[] = {
  {"en", "The connection to the computer this game is hosted on was lost. The game ends here.", "Couldn't join the game."},
  {"mi", "Kua motu te tūhononga ki te rorohiko e whakatū ana i tēnei kēmu. Ka mutu te kēmu i konei.", "Kāore i taea te hono atu ki te kēmu."},
  {"zh-CN", "与创建本局游戏的电脑的连接已断开。本局游戏到此结束。", "无法加入游戏。"},
  {"fr", "La connexion à l’ordinateur qui héberge cette partie a été perdue. La partie s’arrête ici.", "Impossible de rejoindre la partie."},
  {"ru", "Соединение с компьютером, на котором создана эта игра, потеряно. Игра завершена.", "Не удалось присоединиться к игре."},
  {"es", "Se ha perdido la conexión con el equipo que aloja esta partida. La partida termina aquí.", "No ha sido posible unirse a la partida."},
  {"pt-BR", "A conexão com o computador que hospeda esta partida foi perdida. A partida termina aqui.", "Não foi possível entrar na partida."},
  {"de", "Die Verbindung zu dem Computer, der dieses Spiel hostet, ist abgebrochen. Das Spiel endet hier.", "Der Beitritt zum Spiel ist fehlgeschlagen."},
  {"ja", "このゲームをホストしているコンピューターとの接続が切れました。ゲームはここで終了します。", "ゲームに参加できませんでした。"},
  {"ko", "이 게임을 호스트하는 컴퓨터와의 연결이 끊어졌습니다. 게임이 여기서 끝납니다.", "게임에 참가하지 못했습니다."},
  {"it", "La connessione al computer che ospita questa partita è stata persa. La partita finisce qui.", "Impossibile unirsi alla partita."},
  {"pl", "Utracono połączenie z komputerem, który prowadzi tę grę. Gra została zakończona.", "Nie udało się dołączyć do gry."},
  {"uk", "З’єднання з комп’ютером, на якому створено цю гру, втрачено. Гру завершено.", "Не вдалося приєднатися до гри."},
  {"tr", "Bu oyunu kuran bilgisayarla bağlantı kesildi. Oyun burada sona eriyor.", "Oyuna katılınamadı."},
  {"en-x-pirate", "We’ve lost sight o’ the ship what hosts this here game. The game ends here, matey.", "Ye couldn’t board that game."},
};

const Words& Mine()
{
  const std::string language = Language();
  for (const Words& each : WORDS)
    if (language == each.language) return each;
  return WORDS[0];
}

} // namespace

std::string Language()
{
  PogueOverlaySettings settings;
  pogue_overlay_settings_init(&settings);
  std::string wanted = settings.language ? settings.language : "";
  for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"})
    if (const char* value = std::getenv(name); wanted.empty() && value) wanted = value;
  for (const Words& each : WORDS)
    if (wanted == each.language) return wanted;
  for (const Words& each : WORDS)
    if (wanted.size() >= 2 && !std::strncmp(wanted.c_str(), each.language, 2) && (wanted.size() == 2 || !std::isalpha(static_cast<unsigned char>(wanted[2])))) return each.language;
  return "en";
}

namespace sessions {

const char* LostHost() { return Mine().lost_host; }
const char* CantJoin() { return Mine().cant_join; }

} // namespace sessions
} // namespace pogue
