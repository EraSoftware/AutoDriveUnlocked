// The way to a car's controls in the game's program, for car_inputs.h: the game's own code at its own places, as far as the SDKs' sources tell it, and behind
// it a car with controls. Needs g_image, W, need() and put(), and inputTold(), which gets each input that is told: the whole action, with its name in the upper
// half as the game takes it, the value, and for how many ms.
static uint8_t g_carObject[0x100], g_carControls[0x200], g_controlPool[0x200], g_carEngine[0x200];  // the engine's part has the nitrous
static uint16_t g_controlPlaces[0x400];
alignas(16) static uint32_t g_inputsHas[4][4], g_inputsTold[4][4];  // made up: the game's own entries aren't known
static uint64_t g_carKind[2];
static const uint32_t kInputNames[4] = {0x74D5E091, 0xEA0151DC, 0x0E83633C, 0x281E61A5};

static uint64_t inputsLookup(const uint64_t* vehicle) {  // from the two numbers of anything to its object
    need(!(reinterpret_cast<uint64_t>(vehicle) & 15), "aligned");
    return vehicle[0] == 0x21 && vehicle[1] == 0x22 ? reinterpret_cast<uint64_t>(g_carObject) : 0;
}
static bool inputsIsA(const uint8_t* object, uint32_t kind) { return object == g_carObject && kind == 0xF820AAA9; }
static int64_t inputsTell(uint8_t* controls, uint64_t action, const float* pair, int ms, int one) {
    int i = 0;
    while (i < 4 && action != uint64_t(kInputNames[i]) << 32) i++;
    need(controls == g_carControls && i < 4 && one == 1 && ms >= 1 && ms <= 200, "one of the car's inputs, straight");
    need(pair[1] == 0 && pair[0] <= 1 && pair[0] >= (i > 1 ? 0 : -1), "what an input can be");
    if (i < 4) put(g_inputsTold[i], 4, pair[0]), put(g_inputsTold[i], 8, ms);
    inputTold(action, pair[0], ms);
    return 0;
}

static void inputsMemory() {
    static bool done;
    if (done || !g_image) return;
    done = true;
    const auto code = [](size_t at, std::initializer_list<int> bytes) { for (int b : bytes) g_image[at++] = uint8_t(b); };
    const auto aims = [](size_t at, size_t to) { put(g_image, at, int32_t(int64_t(to) - int64_t(at) - 4)); };
    const auto leads = [&](size_t at, uint64_t to) { code(at, {0x48, 0xB8}), put(g_image, at + 2, to), code(at + 10, {0xFF, 0xE0}); };  // mov rax, to; jmp rax
    for (size_t page : {0x437000, 0xD35000, 0x4EC2000, 0x5299000, 0x5057000}) VirtualAlloc(g_image + page, 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    VirtualAlloc(g_image + 0x99AB000, 0x1000, MEM_COMMIT, PAGE_READWRITE);

    // The vehicle's object, or 0.
    leads(0x4372D0, reinterpret_cast<uint64_t>(inputsLookup));
    code(0xD35050, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x76, 0x22, 0x70, 0xFF, 0x48, 0x85, 0xC0, 0x74, 0x1E, 0x48, 0x89, 0xC6, 0x48, 0x8B, 0x00,
                    0xBA, 0xA9, 0xAA, 0x20, 0xF8, 0x48, 0x89, 0xF1, 0xFF, 0x50, 0x08, 0x84, 0xC0, 0x74, 0x09, 0x48, 0x89, 0xF0, 0x48, 0x83, 0xC4, 0x20, 0x5E,
                    0xC3, 0x31, 0xC0, 0x48, 0x83, 0xC4, 0x20, 0x5E, 0xC3});
    g_carKind[1] = reinterpret_cast<uint64_t>(inputsIsA);
    put(g_carObject, 0, static_cast<void*>(g_carKind)), put(g_carObject, 0x30, 2u), put(g_carObject, 0x9C, 0x40000u | 7);

    // Its controls. The three places these references lead to are made up; the game has others.
    code(0x4EC2D10, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x04, 0x00, 0x75, 0x3A, 0x81, 0xE1, 0xFF, 0xFF, 0x01, 0x00, 0x0F, 0xAF, 0x0D,
                     0, 0, 0, 0, 0x48, 0x8B, 0x05, 0, 0, 0, 0, 0x83, 0xC1, 0x0C, 0x0F, 0xB7, 0x04, 0x48, 0x48, 0x3D, 0xFF, 0xFF, 0x00, 0x00, 0x74,
                     0x17, 0x48, 0x8B, 0x0D, 0, 0, 0, 0, 0x48, 0x0F, 0xAF, 0x81, 0xC8, 0x00, 0x00, 0x00, 0x48, 0x03, 0x81, 0xC0, 0x00, 0x00, 0x00, 0xC3,
                     0x31, 0xC0, 0xC3, 0xCC, 0xCC, 0xCC, 0xCC});
    aims(0x4EC2D10 + 23, 0x99AB100), aims(0x4EC2D10 + 30, 0x99AB108), aims(0x4EC2D10 + 52, 0x99AB2A8);
    code(0x50572A0, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x04, 0x00, 0x75, 0x3A, 0x81, 0xE1, 0xFF, 0xFF, 0x01, 0x00, 0x0F, 0xAF, 0x0D,
                     0, 0, 0, 0, 0x48, 0x8B, 0x05, 0, 0, 0, 0, 0x83, 0xC1, 0x12, 0x0F, 0xB7, 0x04, 0x48, 0x48, 0x3D, 0xFF, 0xFF, 0x00, 0x00, 0x74,
                     0x17, 0x48, 0x8B, 0x0D, 0, 0, 0, 0, 0x48, 0x0F, 0xAF, 0x81, 0x28, 0x01, 0x00, 0x00, 0x48, 0x03, 0x81, 0x20, 0x01, 0x00, 0x00, 0xC3,
                     0x31, 0xC0, 0xC3, 0xCC, 0xCC, 0xCC, 0xCC});
    aims(0x50572A0 + 23, 0x99AB100), aims(0x50572A0 + 30, 0x99AB108), aims(0x50572A0 + 52, 0x99AB2A8);
    memset(g_controlPlaces, 0xFF, sizeof g_controlPlaces);
    g_controlPlaces[7 * 64 + 0x12] = 2;
    put(g_controlPool, 0x120, reinterpret_cast<uint64_t>(g_carEngine) - 2 * sizeof g_carEngine), put(g_controlPool, 0x128, uint64_t(sizeof g_carEngine));
    g_controlPlaces[7 * 64 + 12] = 3;
    put(g_image, 0x99AB100, 64u), put(g_image, 0x99AB108, static_cast<void*>(g_controlPlaces)), put(g_image, 0x99AB2A8, static_cast<void*>(g_controlPool));
    put(g_controlPool, 0xC0, reinterpret_cast<uint64_t>(g_carControls) - 3 * sizeof g_carControls), put(g_controlPool, 0xC8, uint64_t(sizeof g_carControls));
    put(g_carControls, 0x1C, 4u), put(g_carControls, 0x20, static_cast<void*>(g_inputsHas));
    put(g_carControls, 0x5C, 4u), put(g_carControls, 0x60, static_cast<void*>(g_inputsTold));
    for (int i = 0; i < 4; i++) g_inputsHas[i][0] = g_inputsTold[i][0] = kInputNames[i];

    // And what they are told.
    code(0x5299A50, {0x48, 0x83, 0xEC, 0x38, 0x8B, 0x44, 0x24, 0x60, 0x4D, 0x8B, 0x10, 0x4C, 0x8D, 0x44, 0x24, 0x30, 0x44, 0x89, 0x4C, 0x24, 0x20,
                     0x41, 0x89, 0xC1, 0x4D, 0x89, 0x10, 0xE8, 0, 0, 0, 0, 0x90, 0x48, 0x83, 0xC4, 0x38, 0xC3});
    aims(0x5299A50 + 28, 0x5299000), leads(0x5299000, reinterpret_cast<uint64_t>(inputsTell));
}
