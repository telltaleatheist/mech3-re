<?php
/**
 * Template Name: Weapons Check
 *
 * The MechWarrior 3 weapons.json, world (gamez) and mech checks, and the turret table: the tools are assets/js/weapon-check.js,
 * assets/js/gamez-check.js, assets/js/gamez-zbd.js (with mech3ax-gamez.wasm and mech3ax-LICENSE.txt beside gamez-edit.js), assets/js/gamez-edit.js, assets/js/mech-check.js, assets/js/reader-zbd.js, assets/js/stock-diff.js (with stock-worlds.json beside it), assets/js/turret-edit.js, assets/js/missile-edit.js, assets/js/mechlib-edit.js, assets/js/vehicle-edit.js and assets/js/pilot-read.js with assets/css/weapon-check.css, enqueued for this template only (functions.php). It reads the files in the browser; nothing is uploaded or kept.
 * Source: mech3-re, tools/weapon-patch/web/. The weapon patch's download button at the top needs the theme's
 * re_latest_release with RE_WEAPON_PATCH_TAGS; without it the button goes to the GitHub releases.
 */
get_header();
?>
<header class="hero slim">
  <div class="wrap">
    <div>
      <h1 class="display text"><?php the_title(); ?></h1>
      <p><strong>For the original 1999 MechWarrior 3</strong> (<code>Mech3.exe</code>, patch 1.2), not for the
        <a href="<?php echo esc_url( home_url( '/mechwarrior-3/' ) ); ?>">MechWarrior 3 Rebuild</a>: the weapon patch
        changes the original game, and these tools check and edit the original game's files.</p>
      <p>For MechWarrior 3 1.2 modders. Give it the weapons.json you made with mech3ax's unzbd, and it says what's wrong,
        on which line, and what it does in the game. Add your weapon-rows.txt and the Mech3Msg.dll you play with to check
        your mech-lab rows too, and sounds.zrd.json from the same reader.zbd to check the sound names. Every tool on
        this page also lists what in the files you give it is already changed from the game's own (the 1.0 or 1.2
        English release), so you can see your mods before you add to them.</p>
    </div>
  </div>
</header>

<main id="content" class="wrap">
  <?php
  while ( have_posts() ) :
	  the_post();
	  if ( trim( get_the_content() ) ) :
		  ?>
    <div class="prose"><?php the_content(); ?></div>
		  <?php
	  endif;
  endwhile;
  // The weapon patch's newest release, asked by the server (the theme's functions.php re_latest_release, by tag).
  $wpr = defined( 'RE_WEAPON_PATCH_TAGS' ) ? re_latest_release( 'mech3-re', RE_WEAPON_PATCH_TAGS ) : null;
  $wpz = $wpr ? re_release_file( 'mech3-re', array( '^mw3-weapon-patch-v.*\.zip$' ), RE_WEAPON_PATCH_TAGS ) : null;
  $wpt = $wpr && ! empty( $wpr['published'] ) ? strtotime( $wpr['published'] ) : 0;
  ?>
  <section class="main-dl" id="weapon-patch">
    <h2 class="display">The weapon patch</h2>
    <p class="what">For the original <code>Mech3.exe</code> 1.2: more weapons in the mech lab, a turret's
      <code>PITCH</code>, <code>ECM_HIDE</code>, <code>FLYOUT_HEALTH_DECIMALS</code> and <code>FLYOUT_IGNORE_OWN</code>. Unzip it to its own folder and
      drag your game folder onto <code>install.cmd</code>; updating from an earlier version is the same drag.</p>
    <div class="btns">
      <?php if ( $wpz ) : ?>
        <a class="btn primary" href="<?php echo esc_url( $wpz['url'] ); ?>"><b>Download <?php echo esc_html( preg_replace( '/^weapon-patch-/', '', $wpr['tag'] ) ); ?></b><span>Windows .zip · <?php echo esc_html( number_format( $wpz['size'] / 1024 ) ); ?> KB</span></a>
        <a class="btn minor" href="<?php echo esc_url( $wpr['url'] ); ?>"><b>What's new</b><span>Release notes</span></a>
      <?php else : ?>
        <a class="btn primary" href="https://github.com/telltaleatheist/mech3-re/releases?q=weapon-patch"><b>Download</b><span>On GitHub</span></a>
      <?php endif; ?>
    </div>
    <?php if ( $wpt ) : ?>
      <p class="under">Released <time id="wp-when" datetime="<?php echo esc_attr( gmdate( 'c', $wpt ) ); ?>"><?php echo esc_html( wp_date( 'F j, Y \a\t g:i a T', $wpt, new DateTimeZone( 'America/New_York' ) ) ); ?></time>. The button always gives the newest version, straight from GitHub.</p>
      <script>
        (function () { // the release time in the visitor's own time zone
          var t = document.getElementById('wp-when'), d = new Date(t.getAttribute('datetime'));
          if (!isNaN(d)) t.textContent = d.toLocaleString(undefined, { year: 'numeric', month: 'long', day: 'numeric', hour: 'numeric', minute: '2-digit', timeZoneName: 'short' });
        })();
      </script>
    <?php endif; ?>
  </section>
  <div id="weapon-check"><p>This check needs JavaScript.</p></div>
  <h2 class="display" id="world">World files (gamez and anim)</h2>
  <p>Give it the zips unzbd writes for a world's gamez.zbd and anim.zbd (or their folders, or one folder holding
    them), and weapons.json if you changed the weapons. It checks what rezbd doesn't: every index points at
    something that exists, each parent and child list agrees, the chain of free node slots never reaches a node in use,
    every node an animation names is in that world (an anim.zbd beside a world without its nodes crashes the mission as
    it starts), and every animation and model a weapon names is there.</p>
  <div id="gamez-check"><p>This check needs JavaScript.</p></div>
  <h2 class="display" id="edit">Edit a world's models (own texture, copied weapons, bigger bullets, a vehicle's own textures)</h2>
  <p>Drop in a world's gamez.zbd and pick what you want done, by weapon or node name: no hunting through
    nodes.json and models.json. You get the edited gamez.zbd back,
    and a list of everything that was changed, where, and why. It says which of the game's worlds the gamez is from, and names the
    download after it (c4gamez.zbd for c4's): rename it to gamez.zbd when you put it back in that world's folder. (If you use unzbd and rezbd, the JSON files go in and out too.)</p>
  <div id="gamez-edit"><p>This tool needs JavaScript.</p></div>
  <details class="ge-how">
    <summary>How this works, and what a new texture name needs</summary>
    <p>Everything runs in your browser; your files aren't uploaded. The edits are made on the JSON files
      unzbd writes, following the recipes modders have worked out by hand. Nothing shared is ever edited:
      a texture slot of its own means a new texture entry, a copy of the material and a copy of the model, and only the
      node you picked points at the copies. When nodes are added, the chain of free node slots in
      nodes.json is moved past them, so the game doesn't overwrite them. The page then runs the world check
      above on the result.</p>
    <p><strong>The texture's picture.</strong> A texture in textures.json is only a name. When a mission
      loads, the game looks for a picture with that name (without the .tif, capital letters don't matter)
      in the game's texture files. If no texture file has one, nothing crashes: the game shows a small red and green
      placeholder square instead. So a new texture name looks right in game only once a picture of that name has been
      added to a texture file. This page doesn't write texture files; the steps below (How to give a vehicle its own textures) show how
      to add a picture to a world's <code>rtexture.zbd</code>, and work for a weapon's texture too (do them in each
      world you gave the new name).</p>
    <p><strong>Where the .zbd work comes from.</strong> Reading and writing gamez.zbd is done by
      <a href="https://github.com/TerranMechworks/mech3ax">mech3ax</a>, the MechWarrior 3 modding community's
      unzbd and rezbd: this page runs mech3ax's own gamez reader and writer, compiled to
      WebAssembly (mech3ax-gamez.wasm, served with this page), so it unpacks and packs in your browser, and
      nothing is uploaded. It is built from a copy of mech3ax that also relinks the free node slots when it writes a world
      (<a href="https://github.com/telltaleatheist/mech3ax/tree/free-chain">source of that copy</a>, commit
      5ea564c), plus a small wrapper that calls it (in mech3-re, tools/weapon-patch/wasm).
      mech3ax is under the
      <a href="https://joinup.ec.europa.eu/collection/eupl/eupl-text-eupl-12">European Union Public Licence 1.2</a>
      (<a href="<?php echo esc_url( get_theme_file_uri( 'assets/js/mech3ax-LICENSE.txt' ) ); ?>">its license text, served with this page</a>), and so is that wasm. The edits on this page are made on the JSON between unpacking and packing.</p>
  </details>
  <details class="ge-how">
    <summary>How to give a vehicle its own textures, step by step</summary>
    <p>A vehicle you copied wears the textures of the one it came from: repaint one, and both change. This gives yours
      textures only it uses, on the vehicle and on its wreck. The other vehicles, and everything else that shares a
      texture with it, stay as they are.</p>
    <ol>
      <li>Make a copy of your game's <code>zbd</code> folder first, so you can always go back.</li>
      <li>Drop the world's <code>gamez.zbd</code> on the box above, the one that already has your vehicle in it.</li>
      <li>Choose <strong>Give a vehicle its own textures</strong>, and your vehicle.</li>
      <li>Tick the textures you want to paint. The ones that belong to the vehicle yours was copied from are ticked already
        (for a copied bulldog: <code>bulldog01</code>, <code>02</code> and <code>03</code>). Parts like the tracks and the engine are shared with much of
        the game: leave them, unless you want to paint those too.</li>
      <li>Press <strong>Make this edit</strong>, then <strong>Download the edited gamez.zbd</strong> and put it back in the world's folder as
        <code>gamez.zbd</code>.</li>
      <li>Below the list of changes the page shows the new names, how to paint their pictures and how to add them to the world's <code>rtexture.zbd</code>, with the
        lines to paste. Press <strong>Download pictures.txt</strong> to keep those steps. This part takes mech3ax's <code>unzbd</code> and
        <code>rezbd</code>.</li>
      <li>Is the vehicle in other worlds too? Do steps 2 to 5 on each of them, with the same textures ticked and the same beginning for the
        names. The names come out the same, so you paint the pictures only once, and add them to each of those worlds' <code>rtexture.zbd</code>.</li>
    </ol>
    <p><strong>Which file the pictures go in.</strong> Every world has its own texture files, in its own folder (<code>zbd\c1</code> and so on).
      Which one the game opens depends on <strong>TEXTURES</strong> in its graphics and audio options: <code>rtexture.zbd</code> at 8 MB,
      <code>rtexture3.zbd</code> at 4 MB, <code>rtexture2.zbd</code> at 2 MB. The steps use <code>rtexture.zbd</code>. If someone will play your mod
      at 4 MB or 2 MB, add the pictures to that file too: the same pictures and the same lines work in all three. With
      <strong>Software Render</strong> as the video device the game uses the files without the r (<code>texture.zbd</code> and so on). Their
      pictures are of another kind, and the steps don't cover them.</p>
    <p><strong>A small red and green checkered square on the vehicle</strong> means the game didn't find the picture: that world's
      <code>rtexture.zbd</code> doesn't have it yet, its name is spelled another way, or the game is using one of the other files. Nothing
      crashes, so it doesn't matter which of the two files you put in the game first.</p>
    <p><strong>Later changes.</strong> To repaint, change the picture in the <code>rtexture.zbd</code> of each world the vehicle is in; the
      <code>gamez.zbd</code> stays as it is. To give the vehicle another of the textures it still shares, do this edit again and tick that one:
      those that are its own already can't be ticked.
      If you copy a vehicle that has its own textures, the copy shares them with it until you do this for the copy too.</p>
  </details>
  <h2 class="display" id="vehicle">Make a new vehicle (a copy of one the game has)</h2>
  <p>Copy the bulldog, harasser, striker, apc or ttruck under a name of your own, with its own health and weapon. The game's own
    vehicle stays as it is, so a mission can have both. Making it doesn't take <code>unzbd</code> or
    <code>rezbd</code>; putting it in a mission does.</p>
  <div id="vehicle-edit"><p>This tool needs JavaScript.</p></div>
  <details class="ge-how">
    <summary>How to make one, step by step</summary>
    <ol>
      <li>Make a copy of your game's <code>zbd</code> folder first, so you can always go back.</li>
      <li>Drop three files on the box above: <code>gamez.zbd</code> and <code>anim.zbd</code> from the world's folder
        (<code>zbd\c1</code> for the first campaign operation), and <code>reader.zbd</code> from the <code>zbd</code> folder itself. If you have
        changed these files before, use your changed ones: everything already in them is kept.</li>
      <li>Pick the vehicle to copy and type the new name, for example <code>myrmidon</code>. Fill in the name players see,
        the health and the weapon, or leave them empty to keep the original's.</li>
      <li>Press <strong>Make this vehicle</strong>. If something isn't right, the page says what and changes nothing.</li>
      <li>To have it in another world too, press <strong>Make it in another world</strong> and drop that world's
        <code>gamez.zbd</code> and <code>anim.zbd</code>. Use the same name again. The page still has your
        <code>reader.zbd</code>, so you don't drop that one twice.</li>
      <li>Press <strong>Download the changed files</strong> and unzip the file you get. It is named after the world and the
        vehicle: <code>c2myrmidon.zip</code>, or <code>c1c2myrmidon.zip</code> with two worlds in it. Its <code>zbd</code> folder is laid out like the
        game's: copy each file over the game's file of the same name, in the same place.</li>
    </ol>
    <p><strong>Put it in a mission.</strong> A new vehicle is in the game only when a mission names it. That part you do by hand, and the page
      writes the lines for you:</p>
    <ol>
      <li>After you make the vehicle, drop the mission's file on the page. <code>readerm1.zbd</code> in the world's folder is mission 1 of that
        world, <code>readerm2.zbd</code> mission 2, and so on.</li>
      <li>Pick the vehicle whose route and orders the new one takes. Pick one that fights, not a truck on its way somewhere.</li>
      <li>Unpack the same file with <code>unzbd</code>, and open its <code>aiv.zrd.json</code> (<code>aiv.json</code> in some versions).</li>
      <li>Go to the end. The last three lines are closing brackets, <code>]</code>, each further to the left. Type a comma after the first
        of the three, and paste the page's lines right below it.</li>
      <li>Pack it again with <code>rezbd</code> and put it back in the world's folder.</li>
    </ol>
    <p>The name in the lines must stay the vehicle's name, <code>_</code> and a number: <code>myrmidon_01</code>. If you move it, keep it
      on its route and at least 30 meters from every other vehicle. Closer together, two can push each other off the route and not come
      back. Then play the mission through: more vehicles on one route can hold each other up. The mission's goals don't wait for the new
      one.</p>
    <p><strong>Always use the files together.</strong> The new <code>gamez.zbd</code> and <code>anim.zbd</code> of a world
      belong to each other and to the new <code>reader.zbd</code>. With only one of them the vehicle doesn't work, or the mission
      doesn't load.</p>
    <p><strong>Your saved games</strong> from before still load, and what was destroyed in them stays destroyed. (Checked in our
      rebuild of the game.)</p>
    <p><strong>Beam weapons.</strong> The original game crashes when a vehicle fires a laser or another beam weapon. Install the weapon patch,
      1.7.0 or later, before you give a vehicle one. The form tells you when the weapon you pick is one of them.</p>
    <p><strong>What can't be copied.</strong> The mobile field base (<code>mobilehq</code>), because the game has its own code for it, and
      <code>stealth</code>, which has no model.</p>
    <p><strong>Its own textures.</strong> The new vehicle wears the original's textures until you give it its own. When you have it in the
      game, put its <code>gamez.zbd</code> in <a href="#edit">Edit a world's models</a> above and choose <strong>Give a vehicle its own
      textures</strong>; the steps are there.</p>
  </details>
  <h2 class="display" id="missiles">Your reader.zbd: what's already changed, and shootable missiles</h2>
  <p>Drop in the game's zbd/reader.zbd, modded or not. First it lists what in it is already changed from
    the game's own (the 1.0 or 1.2 English release): each file, the weapons and turrets you added or changed, which
    shots can already be shot down, and which turrets have an up and down limit. Then every weapon that fires a missile
    is in a table with its FLYOUT_HEALTH: how much damage brings one of its missiles down in flight. Set it,
    click Download, and you get reader.zbd back with only weapons.zrd changed, and in it only
    the weapons you changed: every other mod in the file stays as it is. No command line, zip or JSON needed.</p>
  <div id="missile-edit"><p>This tool needs JavaScript.</p></div>
  <details class="ge-how">
    <summary>How this works, and why shots couldn't be shot down before</summary>
    <p>Everything runs in your browser; your file isn't uploaded. The game can already shoot down a shot in flight: a
      weapon with FLYOUT_HEALTH gets shots that other shots can hit, and every hit (a laser, a machine gun, a
      shell, splash) takes its damage off that health; at 0 the shot is destroyed. The game reads that number as a whole
      number. The one weapon that has it in the game, the turrets' LRM_BG, has it written as
      1.0, which reads as 1,065,353,216, so those missiles never come down to gunfire (AMS downs them a
      different way). Written as 1, any hit brings one down. This comes from reading the game's code; it
      hasn't been checked in a played mission yet.</p>
    <p>"Already changed" compares each file, each weapon and each turret with the game's own by a checksum: this page
      holds only those checksums, not the game's data. A file from another language's release may show as changed even
      if you never touched it.</p>
  </details>
  <h2 class="display" id="turrets">Edit the turrets (aiTurrets, in reader.zbd)</h2>
  <p>Drop in the game's zbd/reader.zbd and every turret in it shows in a table: its health, how far it turns
    side to side (YAW) and how far it aims up and down (PITCH). Change the numbers in the boxes,
    or empty both of a pair to take that limit away, and click Download: you get reader.zbd back with only
    the turrets changed, and every other file in it exactly as it was. Each box is checked as you type, with the same
    rules as the turret check below (a PITCH is two angles from -90 to 90, the lower first). No command line,
    zip or JSON needed.</p>
  <div id="turret-edit"><p>This tool needs JavaScript.</p></div>
  <details class="ge-how">
    <summary>How this works</summary>
    <p>Everything runs in your browser; your file isn't uploaded. reader.zbd is a bundle of the game's
      settings files; the turrets are in the one called aiTurrets.zrd. The page reads the bundle and that file
      the way mech3ax's unzbd does, changes only the numbers you changed, and writes it back the way
      rezbd does. If you change nothing, the download is the very same file. A new limit is added to the
      turret's LIMITS (made if it has none); an emptied pair is taken out. Put the download in the game's
      zbd folder in place of reader.zbd, and keep the original, renamed, to go back.</p>
    <p>The original game reads YAW but ignores PITCH: for the up and down limit you need the
      weapons patch's stand-in IFORCE2.dll, or this rebuild with turretpitch=1 in
      mw3.cfg. The file formats are the ones worked out by
      <a href="https://github.com/TerranMechworks/mech3ax">mech3ax</a> (European Union Public Licence 1.2).</p>
  </details>
  <h2 class="display" id="mechlib">Move a mech's joints and firepoints (mechlib.zbd)</h2>
  <p>For a mech replacement: drop in the game's <code>zbd/mechlib.zbd</code>, choose a mech, and its model shows as a tree
    of its nodes, each with its place. Click one (an elbow is the hand's pivot, a knee the calf's, a shoulder the arm's)
    and move it by an amount or to a place. "With everything under it" moves the node with its model and children;
    "only the pivot" moves the point it turns about and leaves everything you see where it was. The same move is made in
    the low-detail model the game shows far off. Download gives <code>mechlib.zbd</code> back with only that mech's
    models changed.</p>
  <div id="mechlib-edit"><p>This tool needs JavaScript.</p></div>
  <details class="ge-how">
    <summary>What a move does in the game</summary>
    <p>The walk and the other motions only turn the arms, hands, torso and head, so a moved elbow, shoulder, torso pivot
      or firepoint is used as it is. A knee bends where you put it: the game measures the thigh and calf from the model
      when the mech is built and solves the knee each step so the foot lands where the motion puts it. A leg much
      longer or shorter than before may straighten or fold deeper; the page says so. The motions place the hip and the
      feet while the mech moves, but the foot's place still sets the calf's length and, sideways, the stance width, and
      the hip's height sets how deep the mech crouches when its definition gives no crouch height.</p>
    <p>Firepoints are read from the full model when the mech is built, each in its part's frame, so they stay directly
      under their part (the page never moves a node to another parent). Shots hit the models you see, as the part that
      owns them, so where a mech can be hit moves with what you move; a pivot-only move changes neither. The line
      between front and rear torso hits is centred on the torso's pivot.</p>
    <p>Nothing in multiplayer compares <code>mechlib.zbd</code>: every player needs the same file, or mechs look and are
      hit differently on each machine. Everything runs in your browser; the file is read and written with
      <a href="https://github.com/TerranMechworks/mech3ax">mech3ax</a>'s own code (European Union Public Licence 1.2).
      The details, with the game's addresses, are in <code>docs/mechlib.md</code>.</p>
  </details>
  <h2 class="display" id="pilots">Look inside a pilot or a saved loadout (pilots\&lt;name&gt;.mw3, configs\&lt;mech&gt;.mw3)</h2>
  <p>Drop in a pilot from the game's <code>pilots</code> folder and read it as JSON: training, multiplayer and Instant
    Action, then every saved campaign game with the player's mech and its loadout, the mechs, weapons and parts in the
    store, the salvage and the lancemates. Names stand beside the game's numbers. If the mod adds weapons, add its
    <code>weapon-rows.txt</code> and they get their names too. This tool only reads: it doesn't change a file or write one.</p>
  <p>The same box takes the loadouts saved in the mech lab. They're in the game's <code>configs</code> folder, one file for
    each mech (<code>configs\bushwacker.mw3</code>), and the game writes them as it closes. You see every loadout's engine,
    armor, heat sinks, weapons and equipment, and the tech of each: Clan or Inner Sphere. A single loadout exported from the
    mech lab with Ctrl+X (a <code>.m3c</code> file) works too.</p>
  <div id="pilot-read"><p>This tool needs JavaScript.</p></div>
  <details class="ge-how">
    <summary>What's in the file, and what isn't</summary>
    <p>A saved game is two files. The one with the pilot's name holds everything above. The ones in
      <code>pilots\games</code>, one for each saved mission, hold only the state of that world's animations (what was
      destroyed, which doors were open), in another format; this tool tells you when you give it one of those.</p>
    <p><strong>No mech for the player</strong> is what the game itself calls <code>notmech</code>: that saved game has no mech
      to start with. A campaign that hasn't got past its first mission isn't in the file at all: the game makes a new one
      each time. The numbers in <code>unknown</code> are ones whose use isn't known, or is only inside the game. A
      <code>firepoint_number</code> is the weapon's place in the list of firepoints in the mech's <code>dfn</code> file;
      on a weapon that lies in a store it means nothing.</p>
    <p>A <code>configs</code> file with no loadouts in it is normal: it means none were saved for that mech. Each loadout
      carries a checksum, and the original game leaves out a saved loadout whose checksum doesn't fit. So editing one by hand
      doesn't work by itself; <code>checksum_right</code> says whether it fits.</p>
    <p><strong>Clan equipment on an Inner Sphere mech, or the other way around, in a <code>dfn</code> file.</strong> This is
      from the game's code; it hasn't been tried in the game. In a loadout, an equipment line can take a third word,
      <code>"clan"</code> or <code>"sphere"</code>, after the part: <code>("dsink" "rarm" "clan")</code>. That tech then stays
      on for the equipment lines after it, until another line changes it. Weapons get the
      mech's own tech, which is built into the game and not set in its <code>dfn</code>. With the weapon patch, 1.10.0 or
      later, a weapon's line can name its own, in <code>unzbd</code>'s JSON: <code>"tech", ["clan"]</code> beside its
      <code>"group"</code>.</p>
  </details>
  <h2 class="display" id="mechs">Mechs, sounds and missions (dfn, sounds.zrd, mechlib, targets, aiv, detail, interp, aiTurrets)</h2>
  <p>Give it a mech's dfn_&lt;mech&gt;.zrd.json from reader.zbd and its models from
    mechlib.zbd (mech_&lt;mech&gt;.flt.json and mech_&lt;mech&gt;_1.flt.json),
    sounds.zrd.json, or the whole zips unzbd writes. It reads each field as the game does and
    checks what the game acts on: the loadouts' armor, weapons, firepoints, parts and equipment, the model's parts, feet
    and firepoints (a missing one crashes the original), and the sounds' sets, words and groups. A mission's
    targets.zrd.json and aiv.zrd.json (with its reg_*.zrd.json regions and the world's metadata.json from anim.zbd),
    detail.zrd.json and the scripts' interp.json are checked too: the targets' animations, the vehicles' settings,
    orders and radio voices, detail.zrd's conditions and values, and every script command the game would skip. In aiTurrets.zrd.json it checks each turret's LIMITS, and a PITCH (two angles from -90 to 90, the lower first). Add the
    Mech3Msg.dll you play with and every message name (MSG_...) in the reader files is checked against it: a name the
    DLL lacks shows in the game as the name itself.</p>
  <div id="mech-check"><p>This check needs JavaScript.</p></div>
</main>
<?php
get_footer();
