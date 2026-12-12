// Display-only associations between native menu slots and Switch message IDs.
// The labels and their translations live in the player's two source games.
// Renderers still use the SNES cursor, choice order and save identities.
{
    // Guest identities come from character_status, not the current roster
    // slot. The two ghosts share a name; the scenario moogle reuses a lead.
    add("character", 14, "MSG_CHAR_NAME_15");
    add("character", 15, "MSG_CHAR_NAME_16");
    for (unsigned i = 16; i <= 27; ++i)
        add("character", i, "MSG_CHAR_NAME_" + std::to_string(i == 16 ? 17 : i));
    add("character", 28, "MSG_CHAR_NAME_11");
    add("character", 32, "MSG_CHAR_NAME_29");
    add("character", 33, "MSG_CHAR_NAME_30");
    for (unsigned i = 41; i <= 47; ++i)
        add("character", i, "MSG_MON_NAME_275");

    for (unsigned index = 0; index < 20; index += 5)
        add("menu", index, "MSG_SYSTEM_146");
    add("menu", 20, "MSG_SYSTEM_133");
    add("menu", 21, "MSG_SYSTEM_134");
    add("menu", 22, "MSG_SYSTEM_135");
    add("menu", 23, "MSG_SYSTEM_136");
    add("menu", 24, "MSG_SYSTEM_137");
    add("menu", 25, "MSG_SYSTEM_140");
    add("menu", 26, "MSG_SYSTEM_142");
    add("menu", 27, "MSG_SYSTEM_144");
    add("menu", 29, "MSG_SYSTEM_145");
    add("menu", 30, "MSG_SYSTEM_143");
    add("menu", 31, "MSG_SYSTEM_138");
    add("menu", 32, "MSG_SYSTEM_108");
    add("name_prompt", 0, "MSG_SYSTEM_314");

    // Four consecutive fish items have a shared title and separate descriptions.
    // The seven unused SNES-only slots between the solvent and pendant have no
    // counterpart in the remaster.
    for (unsigned i = 0; i < 13; ++i) {
        const unsigned id = i == 12 ? 19 : i;
        const unsigned name = i < 2 ? i + 1 : i < 6 ? 3 : i - 2;
        add_value("rare", id, plain(lookup(std::string("MSG_KEY_NAME_") +
                                          (name < 10 ? "0" : "") + std::to_string(name))));
        add("rare_desc", id, std::string("MSG_KEY_INF_") +
                             (i < 9 ? "0" : "") + std::to_string(i + 1));
    }

    add("itemtitletext", 0, "MSG_SYSTEM_133");
    add("itemoptionusetext", 0, "MSG_SYSTEM_149");
    add("itemoptionarrangetext", 0, "MSG_SYSTEM_150");
    add("itemoptionraretext", 0, "MSG_SYSTEM_151");
    add("itemownedtext", 0, "MSG_SYSTEM_264");
    add("item2handtext", 0, "MSG_SYSTEM_159");
    add("itembushidotext", 0, "MSG_SYSTEM_161");
    add("itemrunictext", 0, "MSG_SYSTEM_162");
    add("itemattackelementtext", 0, "MSG_SYSTEM_164");
    add("itemelementhalftext", 0, "MSG_SYSTEM_165");
    add("itemelementabsorbtext", 0, "MSG_SYSTEM_166");
    add("itemelementnulltext", 0, "MSG_SYSTEM_167");
    add("itemelementweaktext", 0, "MSG_SYSTEM_168");

    for (const auto* panel : {"item", "status", "equip"}) {
        const std::string prefix(panel);
        add(prefix + "strengthtext", 0, "MSG_SYSTEM_197");
        add(prefix + "speedtext", 0, "MSG_SYSTEM_198");
        add(prefix + "staminatext", 0, "MSG_SYSTEM_199");
        add(prefix + "magpwrtext", 0, "MSG_SYSTEM_200");
        add(prefix + "attackpwrtext", 0, "MSG_SYSTEM_201");
        add(prefix + "defensetext", 0, "MSG_SYSTEM_202");
        add(prefix + "evadetext", 0, "MSG_SYSTEM_203");
        add(prefix + "magdeftext", 0, "MSG_SYSTEM_204");
        add(prefix + (prefix == "item" ? "mblocktext" : "magevadetext"), 0, "MSG_SYSTEM_205");
    }
    add("statustitletext", 0, "MSG_SYSTEM_137");
    add("statusyourexptext", 0, "MSG_SYSTEM_195");
    add("statuslevelupexptext", 0, "MSG_SYSTEM_196");
    add("statusleveltext", 0, "MSG_SYSTEM_146");
    add("partyleveltext", 0, "MSG_SYSTEM_146");
    add("partytitletext", 0, "MSG_SYSTEM_320");
    add("party_prompt", 1, "MSG_SYSTEM_326");
    add("party_prompt", 2, "MSG_SYSTEM_327");
    add("party_prompt", 3, "MSG_SYSTEM_328");
    add("finalordermsgtext", 0, "MSG_SYSTEM_332");
    add("finalorderendtext", 0, "MSG_SYSTEM_344");
    add("skillscharleveltext", 0, "MSG_SYSTEM_146");
    add("skillsgenjutext", 0, "MSG_SYSTEM_171");
    add("skillsgenjutitletext", 0, "MSG_SYSTEM_171");
    add("skillsmagictext", 0, "MSG_SYSTEM_172");
    add("skillsbushidotext", 0, "MSG_SYSTEM_173");
    add("skillsbushidotitletext", 0, "MSG_SYSTEM_173");
    add("skillsblitztext", 0, "MSG_SYSTEM_174");
    add("skillsblitztitletext", 0, "MSG_SYSTEM_174");
    add("skillsloretext", 0, "MSG_SYSTEM_175");
    add("skillsloretitletext", 0, "MSG_SYSTEM_175");
    add("skillsragetext", 0, "MSG_SYSTEM_176");
    add("skillsragetitletext", 0, "MSG_SYSTEM_176");
    add("skillsdancetext", 0, "MSG_SYSTEM_177");
    add("skillsdancetitletext", 0, "MSG_SYSTEM_177");
    add("skillsmpneededtext2", 0, "MSG_SYSTEM_257");
    add_value("genjuatleveluptext", 0, lookup("MSG_SYSTEM_180") + " ");
    add("genjulearnratetext", 0, "MSG_SYSTEM_181");
    add("genjulearnpcttext", 0, "MSG_SYSTEM_182");
    // The SNES action reports the owner, without the remaster's follow-up
    // offer to transfer an Esper. Keep the first clause and fill names live.
    const auto owner = lookup("MSG_SYSTEM_183");
    constexpr std::string_view esper_token = "(BEAST_N)";
    const auto actor_token = owner.find("(CHR_N1).");
    if (!owner.starts_with(esper_token) || actor_token == std::string::npos)
        throw std::invalid_argument("Invalid Esper owner message");
    add_value("genjuequiperrormsgtext", 0,
              owner.substr(esper_token.size(), actor_token - esper_token.size()));

    add("equiprhandtext", 0, "MSG_SYSTEM_189");
    add("equiplhandtext", 0, "MSG_SYSTEM_190");
    add("equipheadtext", 0, "MSG_SYSTEM_191");
    add("equipbodytext", 0, "MSG_SYSTEM_192");
    add("equiprelic1text", 0, "MSG_SYSTEM_136");
    add("equiprelic2text", 0, "MSG_SYSTEM_136");
    add("equiptitleequiptext", 0, "MSG_SYSTEM_135");
    add("equipoptionequiptext", 0, "MSG_SYSTEM_135");
    add("relicoptionequiptext", 0, "MSG_SYSTEM_135");
    add("equipoptionoptimumtext", 0, "MSG_SYSTEM_184");
    add("equipoptimummsgtext", 0, "MSG_SYSTEM_193");
    add("equipoptionremovetext", 0, "MSG_SYSTEM_185");
    add("equiptitleremovetext", 0, "MSG_SYSTEM_185");
    add("relicoptionremovetext", 0, "MSG_SYSTEM_185");
    add("equipoptionemptytext", 0, "MSG_SYSTEM_186");
    add("equipemptymsgtext", 0, "MSG_SYSTEM_194");

    add("configtitletext", 0, "MSG_SYSTEM_140");
    add("configbattlemodetext", 0, "MSG_CFG_INF_135");
    add("configbattlespeedtext", 0, "MSG_CFG_INF_136");
    add("configmsgspeedtext", 0, "MSG_CFG_INF_137");
    add("configwaittext", 0, "MSG_CFG_INF_138");
    add("configactivetext", 0, "MSG_CFG_INF_139");
    add("configcursortext", 0, "MSG_CFG_INF_02");
    add("configreequiptext", 0, "MSG_CFG_INF_149");
    add("configsoundtext", 0, "MSG_CFG_INF_12");
    add("configgaugeontext", 0, "MSG_CFG_INF_43");
    add("configgaugeofftext", 0, "MSG_CFG_INF_44");
    add("configslowtext", 0, "MSG_CFG_INF_49");
    add("configfasttext", 0, "MSG_CFG_INF_51");
    add("configoptimumtext", 0, "MSG_SYSTEM_184");
    add("configemptytext", 0, "MSG_SYSTEM_187");

    add("shoptypetext_01", 0, "MSG_SYSTEM_430");
    add("shoptypetext_02", 0, "MSG_SYSTEM_431");
    add("shoptypetext_03", 0, "MSG_SYSTEM_433");
    add("shoptypetext_04", 0, "MSG_SYSTEM_432");
    add("shoptypetext_05", 0, "MSG_SYSTEM_434");
    add("shopgiltext1", 0, "MSG_SYSTEM_143");
    add("shopgiltext2", 0, "MSG_SYSTEM_143");
    add("shopownedtext", 0, "MSG_SYSTEM_264");
    add("shopequippedtext", 0, "MSG_SYSTEM_265");
    add("shoppowertext", 0, "MSG_SYSTEM_201");
    add("shopdefensetext", 0, "MSG_SYSTEM_202");
    add_value("shopoptionstext", 0, lookup("MSG_SYSTEM_261") + "  " + lookup("MSG_SYSTEM_262") +
                                     "  " + lookup("MSG_SYSTEM_263"));
    add("shopbuyqtymsgtext", 0, "MSG_SYSTEM_269");
    add("shopsellqtymsgtext", 0, "MSG_SYSTEM_271");
    add("shopgreetingmsgtext", 0, "S9999_999_a_10");
    add("shopbyemsgtext", 0, "S9999_999_a_11");
    add("shopnotenoughgilmsgtext", 0, "S9999_999_a_12");
    add("shoptoomanymsgtext", 0, "T0001_06_01");
    add("colosseumitemtitletext", 0, "MSG_SYSTEM_338");
    add("colosseumitemmsgtext", 0, "MSG_SYSTEM_339");
    add("colosseumcharmsgtext", 0, "MSG_SYSTEM_340");

    for (unsigned slot = 1; slot <= 3; ++slot) {
        const auto prefix = "saveslot" + std::to_string(slot);
        add(prefix + "leveltext", 0, "MSG_SYSTEM_146");
        add(prefix + "timetext", 0, "MSG_SYSTEM_144");
        add(prefix + "emptytext", 0, "MSG_SYSTEM_211");
    }
    add("newgametext", 0, "MSG_SYSTEM_276");
    add("savetitletext", 0, "MSG_SYSTEM_142");
    add("gameloadyestext", 0, "MSG_SYSTEM_086");
    add("gameloadnotext", 0, "MSG_SYSTEM_087");
    // Preserve the original two- and three-line layouts above the button list.
    const auto loadPrompt = lookup("MSG_SYSTEM_483");
    const auto savePrompt = lookup("MSG_SYSTEM_295");
    const auto middle = loadPrompt.find(' ', loadPrompt.size() / 2 - 1);
    const auto first = savePrompt.find(' '), last = savePrompt.rfind(' ');
    if (middle == std::string::npos || first == std::string::npos || first >= last)
        throw std::invalid_argument("Invalid save or load prompt");
    add_value("gameloadmsgtext1", 0, loadPrompt.substr(0, middle));
    add_value("gameloadmsgtext2", 0, loadPrompt.substr(middle + 1));
    add_value("gamesavemsgtext1", 0, savePrompt.substr(0, first));
    add_value("gamesavemsgtext2", 0, savePrompt.substr(first + 1, last - first - 1));
    add_value("gamesavemsgtext3", 0, savePrompt.substr(last + 1));
}
