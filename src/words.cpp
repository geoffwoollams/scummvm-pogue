#include "words.h"

#include "letters.h"
#include "sessions.h"

#include <pogue_overlay.h>

#include <cctype>
#include <cstdlib>
#include <cstring>

namespace pogue {

namespace {

struct Words
{
  const char *language, *lost_host, *cant_join, *cant_create;
};

const Words WORDS[] = {
  {"en", "The connection to the computer this game is hosted on was lost. The game ends here.", "Couldn't join the game.", "Couldn't create the game."},
  {"mi", "Kua motu te tūhononga ki te rorohiko e whakatū ana i tēnei kēmu. Ka mutu te kēmu i konei.", "Kāore i taea te hono atu ki te kēmu.", "Kāore i taea te hanga te kēmu."},
  {"zh-CN", "与创建本局游戏的电脑的连接已断开。本局游戏到此结束。", "无法加入游戏。", "无法创建游戏。"},
  {"fr", "La connexion à l'ordinateur qui héberge cette partie a été perdue. La partie s'arrête ici.", "Impossible de rejoindre la partie.", "Impossible de créer la partie."},
  {"ru", "Соединение с компьютером-хостом этой игры потеряно. Игра завершена.", "Не удалось присоединиться к игре.", "Не удалось создать игру."},
  {"es", "Se perdió la conexión con el equipo que aloja esta partida. La partida termina aquí.", "No fue posible unirse a la partida.", "No se pudo crear la partida."},
  {"pt-BR", "A conexão com o computador que hospeda esta partida foi perdida. A partida termina aqui.", "Não foi possível entrar na partida.", "Não foi possível criar a partida."},
  {"de", "Die Verbindung zu dem Computer, der dieses Spiel hostet, ist abgebrochen. Das Spiel endet hier.", "Der Beitritt zum Spiel ist fehlgeschlagen.", "Das Spiel konnte nicht erstellt werden."},
  {"ja", "このゲームをホストしているコンピューターとの接続が切れました。ゲームはここで終了します。", "ゲームに参加できませんでした。", "ゲームを作成できませんでした。"},
  {"ko", "이 게임을 호스트하는 컴퓨터와의 연결이 끊어졌습니다. 게임이 여기서 끝납니다.", "게임에 참가하지 못했습니다.", "게임을 만들지 못했습니다."},
  {"it", "La connessione al computer che ospita questa partita è stata persa. La partita finisce qui.", "Impossibile unirsi alla partita.", "Impossibile creare la partita."},
  {"pl", "Utracono połączenie z komputerem, który prowadzi tę grę. Gra została zakończona.", "Nie udało się dołączyć do gry.", "Nie udało się utworzyć gry."},
  {"uk", "З'єднання з комп'ютером-хостом цієї гри втрачено. Гру завершено.", "Не вдалося приєднатися до гри.", "Не вдалося створити гру."},
  {"tr", "Bu oyunu kuran bilgisayarla bağlantı kesildi. Oyun burada sona eriyor.", "Oyuna katılınamadı.", "Ağ oyunu oluşturulamadı."},
  {"zh-TW", "與建立這場遊戲的電腦之間的連線已中斷。遊戲到此結束。", "無法加入遊戲。", "無法建立遊戲。"},
  {"hi", "जिस कंप्यूटर पर यह गेम होस्ट किया गया था, उससे कनेक्शन टूट गया. गेम यहीं खत्म होता है.", "गेम में शामिल नहीं हुआ जा सका.", "गेम नहीं बनाया जा सका."},
  {"id", "Koneksi ke komputer yang menjadi host game ini terputus. Game berakhir di sini.", "Tidak dapat bergabung ke game.", "Tidak dapat menjadi host game."},
  {"vi", "Đã mất kết nối với máy tính mở phòng cho game này. Game kết thúc tại đây.", "Không thể tham gia game.", "Không thể tạo ván chơi."},
  {"th", "ขาดการเชื่อมต่อ\u200Bกับคอมพิวเตอร์\u200Bที่เป็นโฮสต์ของเกมนี้ เกมจบลงตรงนี้", "เข้าร่วมเกมไม่ได้", "เป็นโฮสต์ของเกมไม่ได้"},
  {"ar", "انقطع الاتصال بالكمبيوتر الذي يستضيف هذه اللعبة. تنتهي اللعبة هنا.", "تعذّر الانضمام إلى اللعبة.", "تعذّر إنشاء اللعبة."},
  {"en-x-pirate", "The connection to the computer what hosts this game was lost. The game ends here, matey.", "Blimey, couldn't join the game.", "Blimey, couldn't make the game."},
};

const Words& Mine()
{
  const std::string language = Language();
  for (const Words& each : WORDS)
    if (language == each.language) return each;
  return WORDS[0];
}

// As ScummVM's windows can show it
const char* Shown(const char* text)
{
  return letters::Wanted() ? letters::Prepare(text) : text;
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
  if (wanted.compare(0, 2, "zh") == 0)
    for (const char* place : {"TW", "HK", "MO", "Hant"})
      if (wanted.find(place) == 3) return "zh-TW";
  if (wanted.compare(0, 2, "in") == 0 && (wanted.size() == 2 || !std::isalpha(static_cast<unsigned char>(wanted[2])))) return "id";
  for (const Words& each : WORDS)
    if (wanted.size() >= 2 && !std::strncmp(wanted.c_str(), each.language, 2) && (wanted.size() == 2 || !std::isalpha(static_cast<unsigned char>(wanted[2])))) return each.language;
  return "en";
}

namespace sessions {

const char* LostHost() { return Shown(Mine().lost_host); }
const char* CantJoin() { return Shown(Mine().cant_join); }
const char* CantCreate() { return Shown(Mine().cant_create); }

} // namespace sessions
} // namespace pogue
