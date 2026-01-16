# Kick Gift Badge Extraction

Instructions for AI to extract updated gift badge SVGs from Kick's JavaScript.

## When to Use

User reports gift badges are wrong/outdated and asks to update them from Kick.

## Steps

1. **Launch browser with remote debugging**
   ```bash
   /home/petschm/dev/anti-bot-detection/chromium/src/out/Release/chrome \
     --remote-debugging-port=9222 \
     --no-sandbox \
     --user-data-dir=/tmp/chrome-empty-profile \
     "https://kick.com/xqc"
   ```

2. **Find the JS chunk containing badges**
   - Use Chrome DevTools MCP to list network requests
   - Look for JS files matching `/_next/static/chunks/[0-9]+-*.js`
   - Download each chunk to `/tmp/kick-js/` using curl
   - Search for the badge path signature: `M22.34 9.5L26`

3. **Extract badge components from the chunk**
   ```bash
   # Find all gift badge color variants
   grep -oP 'M22\.34 9\.5L26 4H18L16 7L14 4H6L9\.66 9\.5H4V15\.1H28V9\.5H22\.34Z.{0,30}' /tmp/kick-js/CHUNK.js
   ```

4. **Find the tier mapping function**
   - Search for quantity-based conditionals: `l>0&&l<5`, `l>=5&&l<10`, etc.
   - This reveals which component variable maps to which gift count range

5. **Extract full SVG for each tier**
   - Each badge is a React component like `let i=e=>{...return(0,t.jsxs)("svg",...`
   - Convert JSX structure to SVG XML:
     - `(0,t.jsx)("path",{d:"...",fill:"#COLOR"})` → `<path d="..." fill="#COLOR"/>`
     - `(0,t.jsxs)("g",{clipPath:"...",children:[...]})` → `<g clip-path="...">...</g>`

6. **Update source files**
   - `src/providers/kick/kick_badge_svgs.h` - Add/update `SUB_GIFTER_X_SVG` constants
   - `src/providers/kick/kick_chat_provider.cpp` - Update tier thresholds in `getBadgeImageUrl()` if ranges changed

7. **Verify**
   - Build: `cmake --build build`
   - Render SVGs to `/tmp/kick-badges/` for user preview

## Current Tier Structure

| Variable | Gifts | Colors |
|----------|-------|--------|
| SUB_GIFTER_1_SVG | 1-4 | #53FC18 / #32970E |
| SUB_GIFTER_5_SVG | 5-9 | #2EFAD1 / #00A18D |
| SUB_GIFTER_10_SVG | 10-24 | #DEB2FF / #BC66FF |
| SUB_GIFTER_25_SVG | 25-49 | #FBCFD8 / #F2708A |
| SUB_GIFTER_50_SVG | 50-99 | #FFD899 / #FF9D00 |
| SUB_GIFTER_100_SVG | 100-149 | #DDFED1 / #53FC18 |
| SUB_GIFTER_150_SVG | 150-199 | #93EBE0 / #00CCB3 |
| SUB_GIFTER_200_SVG | 200-249 | #B9D6F6 / #72ACED |
| SUB_GIFTER_250_SVG | 250-299 | #DEB2FF / #BC66FF |
| SUB_GIFTER_300_SVG | 300-349 | #FBCFD8 / #F2708A |
| SUB_GIFTER_350_SVG | 350-399 | #FFD899 / #FF9D00 |
| SUB_GIFTER_400_SVG | 400-449 | #53FC18 / #BC66FF |
| SUB_GIFTER_450_SVG | 450-499 | #53FC18 / #FBC900 |
| SUB_GIFTER_500_SVG | 500+ | #DDFED1 / #53FC18 |
