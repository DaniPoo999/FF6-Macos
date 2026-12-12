// Display crosswalks. Each list runs in native ID order. All values are
// message-key suffixes in the checked Switch edition, not encoded text.
{
    auto range = [&](unsigned first, std::initializer_list<std::uint16_t> ids, auto emit) {
        for (auto id : ids) {
            if (id) emit(first, id);
            ++first;
        }
    };
    auto item = [&](unsigned id, View kind, unsigned key) {
        const auto stem = "MSG_" + std::string(kind);
        add_value("item", id, word(stem + "_NAME_", key));
        add_value("item_desc", id, word(stem + "_INF_", key));
    };
    auto weapon = [&](unsigned id, unsigned key) { item(id, "WEAPON", key); };
    auto armor = [&](unsigned id, unsigned key) { item(id, "ARMOR", key); };
    range(0, {1,2,3,4,5,6,8,9,10,7,17,28,29,18,19,20,30,31,21,32,33,23,22,34,24,35,26,25,27,
              36,37,38,40,41,39,42,43,11,12,13,14,15,16,44,45,46,47,48,49,50,51,
              61,52,53,54,55,56,59,58,57,60,62,63,64,65}, weapon);
    range(68, {66,69,67,70,72,71,68,73,74,77,78,79,80,75,76,81,82,83,84,85,86,87}, weapon);
    range(90, {3,4,5,6,11,7,8,9,10,12,13,15,1,14,2,
               16,17,18,27,19,20,22,30,23,24,21,25,28,29,26,31,32,33,36,35,34,37,38,39,40,41,42,
               43,44,45,47,46,48,49,50,52,54,51,56,53,59,60,67,63,65,61,62,66,64,70,72,69,
               55,57,58,68,71,73}, armor);
    range(163, {88,90,91,95,89,94,93,92}, weapon);
    for (unsigned i = 176; i <= 230; ++i) armor(i, i - 102);
    for (unsigned i = 0; i < 32; ++i)
        item(i < 3 ? 65 + i : i < 8 ? 168 + i : 223 + i, "ITEM", i + 1);
    require(tables.at("item").size() == 255 &&
            std::ranges::none_of(tables.at("item"), [](const auto& s) { return s.empty(); }),
            "Incomplete item translations");

    for (unsigned i = 0; i < 14; ++i) add_value("character", i, word("MSG_CHAR_NAME_", i + 1));
    for (unsigned i = 0; i < 30; ++i)
        if (i != 25) add_value("command", i, word("MSG_CMD_NAME_", i + 1));
    auto magic = [&](unsigned id, unsigned key) {
        add_value("attack", id, word("MSG_MAGIC_NAME_", key));
    };
    auto description = [&](unsigned id, unsigned key) {
        add_value("attack_desc", id, word("MSG_MAG_INF_", key));
    };
    for (unsigned i = 0; i < 54; ++i) {
        const auto key = (i + 9) % 54 + 1;
        magic(i, key);
        description(i, key);
    }
    range(0, {55,59,60,57,73,63,62,66,58,70,72,77,81,78,75,80,79,56,68,65,64,69,67,61,71,74,76},
          [&](unsigned id, unsigned key) {
        add_value("esper", id, word("MSG_MAGIC_NAME_", key));
        add_value("esper_desc", id, word("MSG_MAG_INF_", key));
        magic(id + 54, key + 27);
    });
    range(0, {151,152,153,154,155,156,0,157,158,159,160,161,167,162,163,164,165},
          [&](unsigned id, unsigned key) { add_value("bonus", id, word("MSG_MAG_INF_", key)); });
    range(0, {138,139,140,141,142,143,0,0,0,144,145,146,166,147,148,149,150},
          [&](unsigned id, unsigned key) { add_value("bonus_desc", id, word("MSG_MAG_INF_", key)); });
    for (unsigned i = 0; i < 3; ++i) add_value("attack", 81 + i, word("MSG_ITEM_NAME_", 4 + i));
    magic(84, 188);
    magic(85, 144);
    // Bushido's technique numbers and Slot's internal actions overlap. Keep
    // Bushido labels separate from the generic attack name table.
    for (unsigned i = 0; i < 8; ++i) {
        add_value("bushido", i, word("MSG_MAGIC_NAME_", 273 + i));
        description(85 + i, 130 + i);
        add_value("dance", i, word("MSG_MAGIC_NAME_", 146 + i));
        add_value("dance_desc", i, word("MSG_MAG_INF_", 122 + i));
        magic(93 + i, 109 + i);
        description(93 + i, 82 + i);
        magic(131 + i, 178 + i);
    }
    for (unsigned i = 0; i < 24; ++i) {
        magic(101 + i, 154 + i);
        magic(139 + i, 117 + i);
        description(139 + i, 98 + i);
    }
    add_value("attack", 125, word("MSG_WEAPON_NAME_", 90));
    add_value("attack", 126, word("MSG_WEAPON_NAME_", 91));
    range(127, {141,142,143}, magic);
    add_value("attack", 130, word("MSG_CMD_NAME_", 28));
    for (unsigned i = 163; i <= 237; ++i) {
        if (i == 164 || i == 170) continue;
        if (i == 217) { add("attack", i, "MSG_MON_ATK_92"); continue; }
        magic(i, i + 38 - (i > 164) - (i > 170) - (i > 217));
    }
    add_value("attack", 238, word("MSG_CMD_NAME_", 1));
    for (unsigned i = 0; i < 12; ++i) magic(240 + i, 189 + i);
    range(252, {186,187,145}, magic);
    for (unsigned i = 1; i < 23; ++i) {
        if (i == 8) add_value("map", i, word("MSG_MAP_NAME_", 79));
        else add_value("map", i, word("MSG_ARA_NAME_", i == 12 ? 11 : i > 8 && i < 12 ? i - 1 : i));
    }
    range(23, {8,14,11,18,77,15,16,0,0,9,78,40,30,28,34,52,18,19,21,22,24,2,37,42,39,43,44,
               45,48,38,57,66,0,59,73,51,62,41,35,47,32,17,46,76,75,74,67,0,54,61},
          [&](unsigned id, unsigned key) { add_value("map", id, word("MSG_MAP_NAME_", key)); });
    add("map", 70, "MSG_ARA_NAME_25");
}
