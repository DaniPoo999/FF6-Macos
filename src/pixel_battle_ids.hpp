// Build-time crosswalk. Keep SNES event and AI operands stable while reading
// the words and speaker labels from the selected edition. Successive SNES
// boxes need not have consecutive IDs. Multiple PR captions can also belong
// to one invocation of the top message window.
{
    const auto key_at = [](std::string_view stem, unsigned n) {
        return std::string(stem) + (n < 10 ? "_0" : "_") + std::to_string(n);
    };
    const auto event_lines = [&](std::string_view stem, unsigned first,
                                 std::initializer_list<std::uint16_t> boxes) {
        for (const auto box : boxes) {
            const auto key = key_at(stem, first++);
            const auto who = speaker(key);
            auto text = lookup(key);
            if (!who.empty() && !text.empty()) text = who + ":\n" + text;
            add_value("battle_dialogue", box, text);
        }
    };
    event_lines("E0011_01_323_b", 1, {6, 7, 8, 9, 10, 11});
    event_lines("E0012_01_324_b", 1, {0, 1, 3, 2, 5, 4});
    event_lines("E0017_02_179_b", 1, {31});
    event_lines("E0036_01_021_b", 1, {184,185,186,187,188,189,190,191,192,193,194,195,196,197,198});
    event_lines("E0055_02_343_b", 1, {16,17,18,19,20,21,22,23,24,25,26,27});
    event_lines("E0055_02_343_b", 19, {82});
    event_lines("E0055_03_343_b", 1, {83,85});
    // The SNES accepts directional input immediately. Recombine the command
    // prompt and directional instructions, removing the PR-only submenu step.
    // These are byte ranges in the hash-checked English text assets.
    const auto select = lookup("E0055_03_343_b_05");
    const auto directions = lookup("E0055_03_343_b_11").substr(48);
    const auto prompt = select.substr(3, select.size() - 4) + ", <PRESS>" + directions;
    add_value("battle_dialogue", 84, prompt);
    add_value("battle_dialogue", 86, speaker("E0055_03_343_b_01") + ":\n" + prompt);
    event_lines("E0055_03_343_b", 5, {212});
    auto technique = lookup("E0055_03_343_b_06");
    technique.erase(3, 25);
    technique[3] = static_cast<char>(technique[3] - 'a' + 'A');
    add_value("battle_dialogue", 213, technique);
    event_lines("E0055_03_343_b", 13, {214});
    event_lines("E0055_03_343_b", 9, {215,216});
    event_lines("E0055_04_343_b", 2, {28,29});
    event_lines("E0065_01_347_b", 17, {32,33,34,35,36,37,38,39,40,41,42,43,44,52,53,54,55,56});
    event_lines("E0067_01_062_b", 1, {15,14,12});
    event_lines("E0071_01_062_b", 3, {13});
    event_lines("E0085_01_329_b", 1, {200,201,202,203,204});
    event_lines("E0097_00_999_b", 1, {251,252});
    event_lines("E0115_01_350_b", 1, {47,48,49});
    event_lines("E0239_00_001_b", 1, {254});
    event_lines("E0239_00_001_b", 3, {57,58,76,59,60,61,62,63,248,64,65,66,77,249,67,68,
                                      69,70,71,72,73,74,75,158,159,160,161,162,163,164,78,
                                      165,166,167,168,169,170,171,172,173,174,175,176,177});
    event_lines("E0239_01_999_a", 1, {183,178,179,180,181,182,157});
    event_lines("E0256_06_020_b", 1, {151,152,153,154,155,156});
    event_lines("E0460_01_606_b", 1, {95,96,97,98,99,100,101,102});
    event_lines("E0460_03_606_b", 1, {87,90,91,92,93,89,94});
    event_lines("E0461_02_582_a", 9, {103,104,105,106,107,108,109,110,111,112,113,114,50,115,51,116,117});
    event_lines("E0547_01_425_b", 10, {118,119,120,121,122,123,124,125,126,127,128,129,130,131,132,
                                       240,241,242,243});
    event_lines("E0555_01_180_b", 1, {133,134,135,136,137,138,139,140,141,142,143,144,145,146,147,148,149});
    event_lines("E0555_03_606_b", 1, {208,209,210,211});
    event_lines("E0555_05_180_b", 1, {205,206,207});
    event_lines("E0594_01_431_b", 1, {217,218,219,220,221,222,223,224,225,226,227,228,229,
                                       230,231,232,233,234,235,236,237,238,239});
    event_lines("E0939_01_537_b", 1, {244});
    event_lines("E1004_00_571_b", 1, {245,246,247});

    const auto monster_lines = [&](unsigned id, std::string_view stem, unsigned first, unsigned last = 0) {
        auto text = lookup(key_at(stem, first));
        for (auto line = first + 1; line <= last; ++line)
            text += "\n" + lookup(key_at(stem, line));
        add_value("monster_dialogue", id, text);
    };
    monster_lines(0, "E0401_00_402_b", 1);
    monster_lines(1, "E0547_01_425_b", 5, 6);
    monster_lines(4, "E0344_01_114_b", 15, 18);
    monster_lines(5, "E0011_01_323_b", 7);
    monster_lines(8, "E0067_01_062_b", 4);
    monster_lines(9, "E0065_01_347_b", 15, 16);
    monster_lines(10, "E0055_04_343_b", 1);
    monster_lines(11, "E0065_01_347_b", 5, 6);
    monster_lines(12, "E0065_01_347_b", 1, 4);
    monster_lines(13, "E0065_01_347_b", 7, 9);
    monster_lines(14, "E0065_01_347_b", 11, 12);
    monster_lines(18, "E0055_01_343_b", 1, 2);
    monster_lines(19, "E0344_01_114_b", 1, 3);
    monster_lines(21, "E0256_03_019_b", 1, 2);
    monster_lines(22, "E0344_01_114_b", 9);
    monster_lines(23, "E0344_01_114_b", 14);
    monster_lines(24, "E0344_01_114_b", 13);
    monster_lines(25, "E0344_01_114_b", 7, 8);
    monster_lines(26, "E0344_01_114_b", 10, 11);
    monster_lines(27, "E0394_00_398_b", 1);
    monster_lines(28, "E0394_00_398_b", 2);
    monster_lines(29, "E0394_00_398_b", 3, 6);
    monster_lines(30, "E0344_01_114_b", 5);
    monster_lines(31, "E0405_03_179_b", 9);
    monster_lines(34, "E0565_01_119_b", 1, 2);
    monster_lines(35, "E0239_00_001_b", 2);
    monster_lines(36, "E0241_00_001_b", 1, 3);
    monster_lines(38, "E0405_03_179_b", 8);
    monster_lines(44, "E0405_03_179_b", 1);
    monster_lines(45, "E0405_03_179_b", 2);
    monster_lines(46, "E0371_01_165_b", 1);
    monster_lines(47, "E0552_01_180_b", 2);
    monster_lines(48, "E0371_01_165_b", 2);
    monster_lines(49, "E0405_03_179_b", 3);
    monster_lines(50, "E0405_03_179_b", 7);
    monster_lines(51, "E0405_03_179_b", 4);
    for (unsigned n = 0; n < 5; ++n) monster_lines(56 + n, "E0565_01_119_b", 7 + n);
    monster_lines(66, "E0055_02_343_b", 13, 14);
    monster_lines(67, "E0055_02_343_b", 17, 18);
    monster_lines(68, "M102", 1);
    monster_lines(69, "E0565_01_119_b", 12);
    monster_lines(70, "E0405_03_179_b", 5);
    monster_lines(71, "E0405_03_179_b", 6);
    monster_lines(73, "E0790_00_999_b", 4, 8);
    monster_lines(75, "E0460_01_606_b", 9, 10);
    monster_lines(77, "E0065_01_347_b", 13, 14);
    monster_lines(78, "E0547_01_425_b", 7, 9);
    monster_lines(79, "E0547_01_425_b", 1, 3);
    monster_lines(80, "E0547_01_425_b", 29, 31);
    monster_lines(81, "E0565_00_119_b", 1, 3);
    monster_lines(82, "E0565_00_119_b", 17, 19);
    monster_lines(83, "E0565_00_119_b", 4, 7);
    monster_lines(84, "E0565_00_119_b", 10, 11);
    monster_lines(86, "E0565_00_119_b", 12, 16);
    monster_lines(87, "E0565_00_119_b", 9);
    monster_lines(90, "E0744_01_492_b", 1);
    monster_lines(91, "E0901_01_529_b", 1);
    monster_lines(93, "E0202_01_365_b", 1, 3);
    monster_lines(94, "E0202_01_365_b", 4, 5);
    monster_lines(95, "E0773_01_446_b", 1, 3);
    monster_lines(98, "E0344_01_114_b", 4);
    monster_lines(99, "M103", 1);
    monster_lines(100, "E0901_01_529_b", 2);
    monster_lines(101, "E0992_00_566_b", 8);
    monster_lines(102, "E0992_00_566_b", 9);
    add_value("monster_dialogue", 103, lookup("E0992_00_566_b_06") + "\n" + lookup("E0565_01_119_b_10"));
    monster_lines(104, "E0992_00_566_b", 1);
    monster_lines(115, "E0981_00_551_b", 1);
    monster_lines(118, "E0809_00_498_b", 1);
    monster_lines(122, "E0773_01_446_b", 4, 5);
    monster_lines(124, "E0744_01_492_b", 2);
    monster_lines(125, "E0744_01_492_b", 3);
    monster_lines(126, "E0992_00_566_b", 3);
    monster_lines(127, "E0992_00_566_b", 4);
    monster_lines(128, "E0992_00_566_b", 5);
    monster_lines(129, "E0992_00_566_b", 7);
    monster_lines(130, "E0992_00_566_b", 2);
    monster_lines(131, "E0977_00_554_b", 8);
    monster_lines(133, "E0592_00_431_b", 1, 6);
    monster_lines(134, "M109", 1);
    monster_lines(135, "M109", 2);
    monster_lines(136, "E0996_00_567_b", 1);
    monster_lines(138, "E0744_01_492_b", 4);
    monster_lines(139, "E0977_00_554_b", 1, 7);
    monster_lines(140, "E1004_00_571_b", 4);

    const auto system_message = [&](unsigned id, unsigned key) {
        add("battle_message", id, "MSG_SYSTEM_" + std::to_string(1000 + key).substr(1));
    };
    system_message(0, 132);
    for (unsigned n = 1; n <= 9; ++n) system_message(n, n + 1);
    system_message(10, 10);
    for (unsigned n = 11; n <= 19; ++n) system_message(n, n + 1);
    // These two commands lack standalone PR rejection messages.
    const auto rejection = [&](std::string verb) {
        verb[0] = static_cast<char>(verb[0] - 'A' + 'a');
        return lookup("MSG_SYSTEM_006").substr(0, 6) + verb + "!";
    };
    add_value("battle_message", 20, rejection(lookup("MSG_CMD_NAME_29")));
    for (unsigned n = 21; n <= 29; ++n) system_message(n, n + 1);
    add_value("battle_message", 30, "(ITEM_N)" + lookup("MSG_SYSTEM_065").substr(7));
    system_message(31, 32);
    // The remaster's results page splits labels from their values. Recombine
    // the same fields for the one-line results window used by this engine.
    add_value("battle_message", 32, lookup("MSG_SYSTEM_104") + ": (ITEM_N)");
    add_value("battle_message", 33, lookup("MSG_SYSTEM_104") + ": (ITEM_N) x(NUM)");
    for (unsigned n = 34; n <= 37; ++n) system_message(n, n + 1);
    add_value("battle_message", 38, "(NUM) " + lookup("MSG_SYSTEM_101"));
    add_value("battle_message", 39, "(NUM) " + lookup("MSG_SYSTEM_102"));
    for (unsigned n = 40; n <= 42; ++n) system_message(n, n - 1);
    system_message(43, 71);
    system_message(44, 43);
    system_message(45, 44);
    add_value("battle_message", 46, "(CHA_N): " + lookup("MSG_SYSTEM_107"));
    for (unsigned n = 47; n <= 50; ++n) system_message(n, n - 2);
    system_message(52, 50);
    add_value("battle_message", 53, "(NUM) " + lookup("MSG_SYSTEM_103"));
    system_message(54, 51);
    for (unsigned n = 55; n <= 63; ++n) system_message(n, n - 3);
    for (const auto n : {51U, 64U, 66U})
        add_value("battle_message", n, lookup("MSG_SYSTEM_346") + " " +
                  lookup(n == 51 ? "MSG_SYSTEM_174" : n == 64 ? "MSG_SYSTEM_177" : "MSG_SYSTEM_173"));
    add_value("battle_message", 65, rejection(lookup("MSG_CMD_NAME_09")));
    system_message(67, 64);
    system_message(68, 65);
    for (unsigned n = 148; n <= 152; ++n) system_message(n, n - 82);
    unsigned key = 71;
    for (const auto id : {155U,158U,159U,163U,166U,197U,199U,206U,213U,220U,225U,229U})
        system_message(id, key++);
    system_message(207, 76);
}
