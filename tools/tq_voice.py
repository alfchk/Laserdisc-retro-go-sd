"""
tq_voice.py : voix de Thayer's Quest pour le core laserdisc (Game & Watch).
La puce SSI-263 du jeu ne recoit que des phonemes : rendue par synthese elle est incomprehensible.
Le texte phonetique des phrases (RAM A500) vient d'un dictionnaire de 322 mots + 179 phrases de la ROM
(tq_u33.bin) et de 52 noms d'objets (tq_u1.bin). Ce script donne a chaque mot / phrase son anglais
correct, le fait dire par la voix de Windows (SAPI) et range le tout dans tqvoice.bin, a copier dans
le dossier des ROMs : SD /bios/laserdisc/tq/tqvoice.bin. Le core joue ces enregistrements et affiche
l'anglais en sous-titre (sans le fichier : ancienne voix de synthese + texte phonetique).

    python tq_voice.py <dossier des ROMs tq> [sortie tqvoice.bin]

Format (petit-boutiste) : "TQV1", u32 n, u32 frequence, u32 debut des donnees ;
n fiches : u8 longueur cle, cle (mots phonetiques separes par un espace), u8 longueur anglais, anglais,
u32 position, u32 nombre d'echantillons ; puis echantillons 8 bits signes.
"""
import os, re, struct, subprocess, sys, tempfile, wave

RATE = 11025

# --- mots (cle phonetique normalisee : sans '/', separateurs ' ' '-' ',' -> espace) -> anglais ---
WORDS = {
    '0': 'zero', '1': 'one', 'TOO': 'to', '3': 'three', '4': 'four', '5': 'five', '6': 'six', '7': 'seven',
    '8': 'eight', '9': 'nine', 'A': 'a', 'B': 'be', 'C': 'see', 'D': 'D', 'E': 'E', 'F': 'F', 'G': 'G',
    'H': 'H', 'I': 'I', 'J': 'J', 'K': 'K', 'L': 'L', 'M': 'M', 'N': 'N', 'O': 'O', 'PEE EE': 'P', 'Q': 'Q',
    'R': 'are', 'S': 'S', 'T': 'T', 'U': 'you', 'V': 'V', 'W': 'W', 'X': 'X', 'Y': 'Y', 'Z': 'Z',
    'ENTER': 'enter', 'KL EAR': 'clear', 'YES': 'yes', 'NO': 'no', 'TEN': 'ten', 'ELEV N': 'eleven',
    'TWELVV': 'twelve', 'THIR': 'thir', 'FIF': 'fif', 'TEEN': 'teen', 'TWEN': 'twen', 'TEE': 'ty',
    'HUNDRED': 'hundred', 'TH OUSEND': 'thousand', 'MILLION': 'million', 'POINTER': 'pointer', 'TH': 'th',
    'WELCOME': 'welcome', 'HAL C YON': 'Halcyon', 'PLEEZ': 'please', 'YER': 'your', 'THE': 'the',
    'NAME': 'name', 'ONLY': 'only', 'DAY TT': 'date', 'TIME': 'time', 'DAY': 'day', 'DDTH A NCK': 'thank',
    'OR': 'or', 'THROO': 'through', 'TYPE': 'type', 'IN': 'in', 'ME': 'me', 'SPELL': 'spell', 'ON': 'on',
    'MY': 'my', 'KEYBORD': 'keyboard', 'NEED': 'need', 'LESS': 'less', 'MANY': 'many', 'LETTER': 'letters',
    'SPACE': 'space', 'AGAIN': 'again', 'SORRY': 'sorry', 'THAT': 'that', 'SHORTER': 'shorter',
    'PLAYER': 'player', 'DH': 'd', "CKAN'T": "can't", 'HOLD': 'hold', 'UH': 'a', 'BUT': 'but', 'TRY': 'try',
    'AND': 'and', 'MUCH': 'much', 'ST ART': 'start', 'OVER': 'over', 'DUZ': 'does', 'SOUND': 'sound',
    'RIGHT': 'right', 'WUZ': 'was', 'DID': 'did', 'SZAY': 'say', 'LIKE': 'like', 'OV': 'of', 'CKAN': 'can',
    'WANT': 'want', 'NOT': 'not', 'NUMBER': 'number', 'JUST': 'just', 'THIS': 'this', 'IT': 'it',
    'SIMPLE': 'simple', 'CHOICE': 'choice', 'NAA OW': 'now', "DDON'T": "don't", 'SHSHY': 'shy',
    'SLEEPING': 'sleeping', 'ACKT': 'act', 'LYVELY': 'lively', 'DOO': 'do', 'HAV': 'have', 'FIRST': 'first',
    'GIHV': 'give', 'AIRER': 'error', 'SPELLING': 'spelling', 'NUTHING': 'nothing', 'WILL': 'will',
    'IS': 'is', 'LIGHTEST': 'lightest', 'BURDDEHN': 'burden', 'CKAUST': 'cost', 'HANDED': 'handed',
    'LOT': 'lot', 'AN': 'an', 'MINETT': 'minute', 'AWWER': 'hour', 'MONTH': 'month', 'YE ER': 'year',
    'SMALL': 'small', 'BIG': 'big', 'POINTSS': 'points', 'WHEN': 'when', 'GUESS': 'guess',
    'BEAUTY': 'beauty', 'WOE NT': "won't", 'DIFFRENT': 'different', 'CHECK': 'check',
    'KRE8EVLY': 'creatively', 'CLOCK': 'clock', 'WORK': 'work', 'HERE': 'here', 'WOONDED': 'wounded',
    'MUST': 'must', 'DROPPP': 'drop', 'SOMETHING': 'something', 'CAAN TTIN U': 'continue',
    'CHOOSE': 'choose', 'ITE M': 'item', 'DROPPTT': 'dropped', 'SCKOOR': 'score',
    'ENTER TAINMENT': 'entertainment', 'KHET': 'get', 'MAKE': 'make', 'ANUTHOR': 'another', 'GO': 'go',
    'BATHROOM': 'bathroom', 'PLUCG': 'plug', 'REPEAT': 'repeat', 'AFTER': 'after', 'JAHNUARY': 'January',
    'FEBHUARY': 'February', 'MARCH': 'March', 'APRUL': 'April', 'MAY': 'may', 'JUNE': 'June',
    'JULY': 'July', 'AUGUST': 'August', 'SEPTEMBER': 'September', 'OCTOBER': 'October',
    'NO VEMBER': 'November', 'D CEMBER': 'December', 'SUNDAY': 'Sunday', 'MUNDAY': 'Monday',
    'TOOZDAY': 'Tuesday', 'WENZDAY': 'Wednesday', 'THURZDAY': 'Thursday', 'FRIDAY': 'Friday',
    'SATURDAY': 'Saturday', 'SECOND': 'second', 'TTHERD': 'third', 'NODE': 'node', 'SPECIAL': 'special',
    'REG ULAR': 'regular', 'IF': 'if', 'VOICE': 'voice', 'PPRINTT': 'print', 'ELSE': 'else',
    'PRESS': 'press', 'KEEEE': 'key', 'COME': 'come', 'WHAT': 'what', 'REMEMBER': 'remember',
    'PLAYED': 'played', 'PLAYING': 'playing', 'READY': 'ready', 'USE': 'use', 'MICROPHONE': 'microphone',
    'CARTRIDGE': 'cartridge', 'GAME': 'game', 'UP DATE': 'update', 'INSERT': 'insert', 'REMOVE': 'remove',
    'DISK': 'disk', 'SOUNDS': 'sounds', 'FRENCH': 'French', 'PARDON': 'pardon', 'PLAY': 'play',
    'INSTRUCCSHUNS': 'instructions', 'LAST': 'last', 'HAZ': 'has', 'MADE': 'made', 'LAW ST': 'lost',
    'TURN': 'turn', 'AWFF': 'off', 'POWER': 'power', 'RE INSERT': 'reinsert', 'COMBINE': 'combine',
    'PART': 'part', 'CALL': 'call', 'LY VZ': 'lives', 'LIFE': 'life', 'ALL': 'all', 'LEFT': 'left',
    'IN EE': 'any', 'THEM': 'them', 'SAVED': 'saved', 'PAA SCEHBL': 'possible', 'OUT': 'out',
    'WAIT': 'wait', 'VERIFICATION': 'verification', 'CHANCE': 'chance', 'WWORD': 'words',
    'MESSIDJ': 'message', 'CUNTROAL': 'control', 'REMOTE': 'remote', 'MODE': 'mode', 'SHER ER': 'sure',
    'LAY': 'lay', 'HINT': 'hint', 'BELIEVE': 'believe', 'LER ERN': 'learn', 'OWWN': 'own',
    'RE PLAY': 'replay', 'DIED': 'died', 'SAVE': 'save', 'NEXT': 'next', 'TAKE': 'take', 'SOE': 'so',
    'FROM': 'from', 'WERNT': "weren't", 'THEY': 'they', 'DISCRIBE': 'describe', 'FITTING': 'fitting',
    'WELL': 'well', 'LET': 'let', 'WOULD': 'would', 'FUTURE': 'future', 'USSOOM': 'assume',
    'CKALMM': 'calm', 'DOWN': 'down', 'SPEAK': 'speak', 'PLAINLY': 'plainly', 'RILLAX': 'relax',
    'CKALMLY': 'calmly', 'B WAIR': 'beware', 'HEEEE': 'he', 'FAH AST': 'fast', 'WAH ER': 'water',
    'WUZNT': "wasn't", 'NICE': 'nice', 'BAH AHCK': 'back', 'CUNSISTANTLY': 'consistently', 'BIN': 'been',
    'X PL N A SHON': 'explanation', 'FUHNCKSHUN': 'function', 'UH UHP': 'up',
    'CUNNGRADJULL A SHUNS': 'congratulations', 'WUN': 'one', 'BOANESS': 'bonus', 'IMPROVED': 'improved',
    'HY': 'high', 'OALD': 'old', 'NNU': 'new', 'WITH': 'with', 'TESST': 'test', 'SYNTHESIZER': 'synthesizer',
    'LAZER': 'laser', 'COMPLETE': 'complete', 'END': 'end', 'THROUGH': 'through',
    'RECUG NISHUN': 'recognition', 'FRASE': 'phrase', 'ACTION': 'action', 'STILL': 'still',
    'VERIFY': 'verify', 'RAM': 'RAM', 'ROM': 'ROM', 'DIAGNOSTICS': 'diagnostics', 'MENU': 'menu',
    'CHIP': 'chip', 'DISPLAY': 'display', 'MONITOR': 'monitor', 'COMMUNICATION': 'communication',
    'LEENK': 'link', 'EDD': 'ed', 'SPINNING': 'spinning', 'INISHAL IZING': 'initializing',
    'SYSTUM': 'system', 'RE STARTING': 'restarting', 'U U 1': '', 'U U 2': '',
    # objets / lieux (tq_u1.bin)
    'BLACK': 'black', 'MACE': 'mace', 'HUNTING': 'hunting', 'HORN': 'horn', 'ORB': 'orb', 'KWOED': 'Quoid',
    'SILVER': 'silver', 'MEHD AL YUHN': 'medallion', 'CROWN': 'crown', 'BLUD': 'blood', 'SOERD': 'sword',
    'CRYSTULL': 'crystal', 'CIRCLET': 'circlet', 'AM U LET': 'amulet', 'SSEPTER': 'scepter', 'CKOLD': 'cold',
    'FIRE': 'fire', 'ON IX': 'onyx', 'SEAL': 'seal', 'DAGGER': 'dagger', 'UNDERSTANDING': 'understanding',
    'SEAING': 'seeing', 'RELEASE': 'release', 'STAH AHPHFF': 'staff', 'BOE': 'bow', 'CKOIN': 'coin',
    'CHALICE': 'chalice', 'WHEAT': 'wheat', 'SHIELD': 'shield', 'THAYER': 'Thayer', 'QUEST': 'quest',
    'LAANNG': 'Lang', 'DOR': 'Dor', 'STAY': 'stay', 'AWAY': 'away', 'GIHLD HALL': 'guild hall',
    'Q OOT': 'Koot', 'GREAT': 'great', 'SUH UH UHCKER ER ER ER': 'sucker', 'MISTY': 'misty',
    'PAH ATH': 'path', 'ROOHD': 'road', 'RETURN': 'return', 'IMERJ N CEE': 'emergency', 'WASTED': 'wasted',
    'SHIMMER ING': 'shimmering', 'O A SIS': 'oasis', 'CLIPH': 'cliff', 'X PECT': 'expect',
    'FLAY CK E': 'flaky', 'HEE EALED': 'healed', 'REL IC': 'relic',
}

# nombres composes (le jeu les ecrit en morceaux : "FIF-TEE", "THIR TEEN TH")
_U = {'4': 'four', '6': 'six', '7': 'seven', '8': 'eigh', '9': 'nine'}
NUMS = {'THIR TEEN': 'thirteen', 'FIF TEEN': 'fifteen', 'TWEN TEE': 'twenty', 'THIR TEE': 'thirty',
        'FIF TEE': 'fifty', '8 TEEN': 'eighteen', '8 TEE': 'eighty', 'FIF TH': 'fifth', 'TEN TH': 'tenth',
        'ELEV N TH': 'eleventh', 'TWELVV TH': 'twelfth', 'THIR TEEN TH': 'thirteenth',
        'FIF TEEN TH': 'fifteenth', 'TWEN TEE TH': 'twentieth', 'THIR TEE TH': 'thirtieth', '8 TH': 'eighth',
        '9 TH': 'ninth', '8 TEEN TH': 'eighteenth', '4 TEE': 'forty'}
for d, w in _U.items():
    NUMS.setdefault(d + ' TEEN', (w if d != '8' else 'eigh') + 'teen')
    NUMS.setdefault(d + ' TEE', w + 'ty')
    NUMS.setdefault(d + ' TH', w + 'th')
    NUMS.setdefault(d + ' TEEN TH', (w if d != '8' else 'eigh') + 'teenth')

# phrases (texte phonetique sans les marques (#) (%) (*) n -> '|') -> anglais, un morceau par segment
PHRASES = [
    ('TYPE IN YER NAME 4 ME', 'Type in your name for me.'),
    ('SPELL YER NAME ON MY KEYBORD', 'Spell your name on my keyboard.'),
    ('ENTER YER NAME PLEEZ', 'Enter your name, please.'),
    ('PLEEZ ENTER YER NAME', 'Please enter your name.'),
    ('THAT TOO MANY LETTER TRY AGAIN', "That's too many letters. Try again."),
    ('SORRY MAKE IT SHORTER PLEEZ', 'Sorry, make it shorter please.'),
    ("I CKAN'T HOLD THAT MANY LETTER TRY AGAIN AND", "I can't hold that many letters. Try again and"),
    ('THAT TOO MUCH 4 ME', "That's too much for me."),
    ('DUZ THAT SOUND RIGHT TOO U', 'does that sound right to you?'),
    ('WUZ THAT O K', 'was that OK?'),
    ('DID I SZAY YER NAME RIGHT', 'Did I say your name right?'),
    ('DOO U LIKE THE SOUND OV THAT', 'Do you like the sound of that?'),
    ("U CKAN SPELL YER NAME CKAN'T U", "You can spell your name, can't you?"),
    ('ONLY LETTER A THROO Z PLEEZ TRY AGAIN', 'Only letters A through Z please. Try again.'),
    ('I WANT YER NAME NOT YER NUMBER', 'I want your name, not your number.'),
    ('JUST THE LETTER THIS TIME', 'Just the letters this time.'),
    ('ENTER YES OR NO', 'Enter yes or no.'),
    ('IT A SIMPLE CHOICE', "It's a simple choice."),
    ('YES OR NO ONLY PLEEZ', 'Yes or no only, please.'),
    ('PLEEZ ENTER YES OR NO', 'Please enter yes or no.'),
    ("DDON'T B SHSHY", "Don't be shy."),
    ('DID U GO TOO THE BATHROOM', 'Did you go to the bathroom?'),
    ('R U SLEEPING', 'Are you sleeping?'),
    ('ACKT LYVELY NAA OW', 'Act lively now!'),
    ('ACKT LYVELY NEXT TIME', 'Act lively next time.'),
    ("U DOO HAV UH NAME DDON'T U", "You do have a name, don't you?"),
    ('TYPE IN YER NAME FIRST', 'Type in your name first.'),
    ('THAT WOE NT DOO NAME LESS', "That won't do, nameless."),
    ('TRY AGAIN', 'Try again.'),
    ('U HAV NUTHING', 'You have nothing.'),
    ('U HAV NO ITE M', 'You have no items.'),
    ('U R M T HANDED', 'You are empty handed.'),
    ('U HAV LOT OV NUTHING', 'You have a lot of nothing.'),
    ('U ONLY HAV', 'You only have'),
    ('U NAA OW HAV', 'You now have'),
    ('TYPE AN A 4 A M OR PEE EE 4 PEE EE M', 'Type an A for A.M. or P for P.M.'),
    ('PLEEZ TYPE A NUMBER 4 THE', 'Please type a number for the'),
    ('PLEEZ TYPE NUMBER ONLY', 'Please type numbers only.'),
    ('SORRY YER NUMBER IS TOO', 'Sorry, your number is too'),
    ('I HAV A POINTER 4 U', 'I have a pointer for you.'),
    ('DOO U WANT IT', 'Do you want it?'),
    ('BUT IT WILL CKAUST U', 'But it will cost you'),
    ('POINTSS DOO U WANT IT', 'points. Do you want it?'),
    ("I GUESS U DDON'T WANT A POINTER", "I guess you don't want a pointer."),
    ('O K SLEEPING BEAUTY NO POINTER 4 U', 'OK, sleeping beauty, no pointer for you.'),
    ('O K I WOE NT GIHV U THE POINTER', "OK, I won't give you the pointer."),
    ('TRY A DIFFRENT SPELLING', 'Try a different spelling.'),
    ('SPELL IT LIKE IT SOUND', 'Spell it like it sounds.'),
    ('SPELL KRE8EVLY', 'Spell creatively.'),
    ("U DDON'T HAV", "you don't have"),
    ('WOE NT WORK HERE', "won't work here."),
    ("U DDON'T HAV THAT CHOICE HERE", "You don't have that choice here."),
    ('U R WOONDED', 'You are wounded.'),
    ('CHOOSE THE ITE M U WANT TOO DROPPP', 'Choose the item you want to drop.'),
    ('PRESS THE KEEEE TOO UP DATE', 'Press the key to update.'),
    ('U HAV DROPPTT', 'You have dropped'),
    ('WELCOME TOO HAL C YON', 'Welcome to Halcyon.'),
    ('YER SCKOOR IS', 'Your score is'),
    ('U MUST DROPPP SOMETHING TOO KHET', 'You must drop something to get'),
    ('PLEEZ INSERT THE DISK', 'Please insert the disk.'),
    ('PLEEZ REMOVE THE DISK', 'Please remove the disk.'),
    ('MAKE ANUTHOR CHOICE', 'Make another choice.'),
    ('THAT WOE NT WORK HERE', "That won't work here."),
    ('DDTH A NCK U', 'Thank you.'),
    ('PLEEZ PLUCG IN THE KEYBORD', 'Please plug in the keyboard.'),
    ('REPEAT AFTER ME', 'Repeat after me.'),
    ('CKAN U SZAY', 'Can you say'),
    ('PLEEZ SZAY', 'Please say'),
    ('COME AGAIN', 'Come again?'),
    ('TOO DAY IS', 'Today is'),
    ('U R NAA OW IN', 'You are now in'),
    ('IF I HAV YER VOICE PPRINTT PLEEZ SZAY YER NAME OR ELSE PRESS IN EE KEEEE',
     'If I have your voice print, please say your name, or else press any key.'),
    ("I DDON'T REMEMBER YER VOICE", "I don't remember your voice."),
    ('DOO U WANT TOO MAKE A VOICE PPRINTT', 'Do you want to make a voice print?'),
    ('I C U HAV PLAYED B 4', 'I see you have played before,'),
    ('WHAT DID U SZAY', 'What did you say?'),
    ('SZAY AGAIN', 'Say again?'),
    ('DOO U WANT TOO CAAN TTIN U YER GAME', 'Do you want to continue your game?'),
    ('I WILL ST ART U OVER AGAIN', 'I will start you over again.'),
    ('DOO U WANT TOO C YER ITE M', 'Do you want to see your items?'),
    ('GIHV ME A NUMBER 4 THE', 'Give me a number for the'),
    ('TYPE IN A NUMBER 4 THE', 'Type in a number for the'),
    ('YER NAME SOUNDS FRENCH TOO ME', 'Your name sounds French to me.'),
    ('R U FRENCH', 'Are you French?'),
    ('SOUND 9 TOO ME', 'sounds fine to me.'),
    ('DOO U WANT TOO PLAY', 'Do you want to play?'),
    ('PRESS THE HAL C YON KEEEE 4 INSTRUCCSHUNS', 'Press the Halcyon key for instructions.'),
    ('THE TIME IS', 'The time is'),
    ('LAST PLAYED', 'Last played'),
    ('AND HAZ MADE A VOICE PPRINTT', 'and has made a voice print.'),
    ('U HAV', 'You have'),
    ('LY VZ LEFT', 'lives left.'),
    ('CKAN I CALL U', 'Can I call you'),
    ('PLAYER AIRER CHECK THE PLAYER', 'Player error. Check the player.'),
    ('I C U ALL READY HAV A VOICE PPRINTT U MAY USE THE MICROPHONE',
     'I see you already have a voice print. You may use the microphone.'),
    ('LAST TIME U PLAYED U LAW ST ALL YER LY VZ 4 I WILL ST ART U OVER',
     'Last time you played, you lost all your lives, so I will start you over.'),
    ('LAST TIME U PLAYED YER SCKOOR WUZ', 'Last time you played, your score was'),
    ('CHOOSE THE ITE M TOO COMBINE', 'Choose the item to combine.'),
    ('IS NOT HERE', 'is not here.'),
    ('PLEEZ TURN AWFF THE POWER AND RE INSERT THE CARTRIDGE',
     'Please turn off the power and reinsert the cartridge.'),
    ('U CKAN CAAN TTIN U NAA OW', 'You can continue now.'),
    ('I HAV SAVED YER GAME', 'I have saved your game.'),
    ('DOO U WANT TOO CAAN TTIN U PLAYING', 'Do you want to continue playing?'),
    ('OUT OV A PAA SCEHBL', 'out of a possible'),
    ('PLEEZ WAIT 4 PLAYER VERIFICATION', 'Please wait for player verification.'),
    ('U HAV BUT 1 LIFE LEFT', 'You have but one life left.'),
    ('THIS IS YER LAST CHANCE', 'This is your last chance.'),
    ('THAT WUZ YER LAST CHANCE', 'That was your last chance.'),
    ('PLEEZ ENTER THE DAY TT', 'Please enter the date.'),
    ('I C U HAV NO DISK IN THE PLAYER', 'I see you have no disk in the player.'),
    ('DOO U WANT TOO UP DATE ALL THE WWORD', 'Do you want to update all the words?'),
    ('DOO U HAV AN R D I OR L D 7 HUNDRED PLAYER', 'Do you have an R.D.I. or L.D. 700 player?'),
    ('TYPE IN YER MESSIDJ', 'Type in your message.'),
    ('U NEED UH VOICE PPRINTT TOO UP DATE', 'You need a voice print to update.'),
    ('REMOTE CUNTROAL MODE MAKE SHER ER THE OVER LAY IS REMOVE DH',
     'Remote control mode. Make sure the overlay is removed.'),
    ('NO POINTER HERE', 'no pointer here.'),
    ('I DOO NOT BELIEVE U NEED A POINTER', 'I do not believe you need a pointer.'),
    ('I ONLY GIHV POINTER WHEN U NEED THEM', 'I only give pointers when you need them.'),
    ('U MUST LER ERN ON YER OWWN', 'You must learn on your own.'),
    ('DISK SPINNING UH UHP', 'Disk spinning up.'),
    ('PLEEZ WAIT', 'Please wait.'),
    ('INISHAL IZING SYSTUM', 'Initializing system.'),
    ('YER TIME IS UH UHP', 'Your time is up!'),
    ('U JUST LAW ST A LIFE', 'You just lost a life.'),
    ('PRESS IN EE KEEEE TOO CAAN TTIN U', 'Press any key to continue.'),
    ('O K', 'OK.'),
]

LETTERS = {'#' + c: c for c in 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'}   # epellation des noms inconnus


def norm(s):
    s = s.upper().replace('/', '')
    return ' '.join(t for t in re.split(r"[\s,\-?.!()%#*]+", s) if t)


def entries():
    e = {}
    for k, v in list(WORDS.items()) + list(NUMS.items()) + PHRASES + list(LETTERS.items()):
        k = norm(k) if not k.startswith('#') else k
        if k and v and k not in e:
            e[k] = v
    return e


def check_rom(rom_dir, e):
    """tous les mots du dictionnaire de la ROM ont-ils une fiche ?"""
    d = open(os.path.join(rom_dir, 'tq_u33.bin'), 'rb').read()
    u1 = open(os.path.join(rom_dir, 'tq_u1.bin'), 'rb').read()
    words = []
    i = 0x5F01
    while i < 0x686B:
        l = d[i]; words.append(d[i + 1:i + 1 + l].decode('latin1')); i += 1 + l
    i = u1.find(b'BL/A/CK') - 1
    while 0 <= i < len(u1) and 1 <= u1[i] <= 60:
        words.append(u1[i + 1:i + 1 + u1[i]].decode('latin1')); i += 1 + u1[i]
    miss = [w for w in words if norm(w) and norm(w) not in e and w not in ('n', '(*)', '(%)', '(#)')]
    if miss:
        print('mots sans anglais :', miss)
    return len(words)


def render(texts, tmp):
    """SAPI (System.Speech) : un .wav 11025 Hz 16 bits mono par texte."""
    lst = os.path.join(tmp, 'list.txt')
    with open(lst, 'w', encoding='utf-8') as f:
        for i, t in enumerate(texts):
            f.write('%d\t%s\n' % (i, t))
    ps = os.path.join(tmp, 'say.ps1')
    with open(ps, 'w', encoding='utf-8-sig') as f:
        f.write(r'''
Add-Type -AssemblyName System.Speech
$s = New-Object System.Speech.Synthesis.SpeechSynthesizer
$v = $s.GetInstalledVoices() | Where-Object { $_.VoiceInfo.Culture.Name -like 'en-*' } | Select-Object -First 1
if ($v) { $s.SelectVoice($v.VoiceInfo.Name) }
$s.Rate = 0
$fmt = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(11025, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen, [System.Speech.AudioFormat.AudioChannel]::Mono)
Get-Content -Encoding UTF8 "%s" | ForEach-Object {
  $p = $_.Split("`t", 2)
  $s.SetOutputToWaveFile("%s\" + $p[0] + ".wav", $fmt)
  $s.Speak($p[1])
}
$s.SetOutputToNull()
''' % (lst, tmp))
    subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', ps], check=True,
                   stdin=subprocess.DEVNULL)
    out = []
    for i in range(len(texts)):
        w = wave.open(os.path.join(tmp, '%d.wav' % i), 'rb')
        a = w.readframes(w.getnframes()); w.close()
        smp = struct.unpack('<%dh' % (len(a) // 2), a)
        # silences du debut et de la fin retires (garde 20 ms)
        th = 300
        b = 0
        while b < len(smp) and abs(smp[b]) < th: b += 1
        e = len(smp)
        while e > b and abs(smp[e - 1]) < th: e -= 1
        b = max(0, b - 220); e = min(len(smp), e + 220)
        out.append(bytes((max(-128, min(127, x >> 8)) & 0xFF) for x in smp[b:e]))
    return out


def main():
    if len(sys.argv) < 2:
        print(__doc__); sys.exit(1)
    rom_dir = sys.argv[1]
    dst = sys.argv[2] if len(sys.argv) > 2 else os.path.join(rom_dir, 'tqvoice.bin')
    e = entries()
    n = check_rom(rom_dir, e)
    keys = list(e.keys())
    texts = [e[k] for k in keys]
    print('%d mots dans la ROM, %d fiches, rendu SAPI...' % (n, len(keys)))
    with tempfile.TemporaryDirectory() as tmp:
        pcm = render(texts, tmp)
    head = bytearray()
    data = bytearray()
    for k, t, p in zip(keys, texts, pcm):
        kb, tb = k.encode('ascii'), t.encode('ascii')
        head += bytes([len(kb)]) + kb + bytes([len(tb)]) + tb + struct.pack('<II', len(data), len(p))
        data += p
    with open(dst, 'wb') as f:
        f.write(b'TQV1' + struct.pack('<III', len(keys), RATE, 16 + len(head)))
        f.write(head); f.write(data)
    print('%s : %d fiches, %.1f s de voix, %d Ko' % (dst, len(keys), len(data) / RATE, (16 + len(head) + len(data)) // 1024))


if __name__ == '__main__':
    main()
