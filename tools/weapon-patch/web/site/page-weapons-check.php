<?php
/**
 * Template Name: Weapons Check
 *
 * The MechWarrior 3 weapons.json, world (gamez) and mech checks, and the turret table: the tools are assets/js/weapon-check.js,
 * assets/js/gamez-check.js, assets/js/gamez-zbd.js (with mech3ax-gamez.wasm and mech3ax-LICENSE.txt beside gamez-edit.js), assets/js/gamez-edit.js, assets/js/mech-check.js, assets/js/reader-zbd.js and assets/js/turret-edit.js with assets/css/weapon-check.css, enqueued for this template only (functions.php). It reads the files in the browser; nothing is uploaded or kept.
 * Source: mech3-re, tools/weapon-patch/web/.
 */
get_header();
?>
<header class="hero slim">
  <div class="wrap">
    <div>
      <h1 class="display text"><?php the_title(); ?></h1>
      <p>For MechWarrior 3 1.2 modders. Give it the weapons.json you made with mech3ax's unzbd, and it says what's wrong,
        on which line, and what it does in the game. Add your weapon-rows.txt and the Mech3Msg.dll you play with to check
        your mech-lab rows too, and sounds.zrd.json from the same reader.zbd to check the sound names.</p>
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
  ?>
  <div id="weapon-check"><p>This check needs JavaScript.</p></div>
  <h2 class="display" id="world">World files (gamez and anim)</h2>
  <p>Give it the zips unzbd writes for a world's gamez.zbd and anim.zbd (or their folders, or one folder holding
    them), and weapons.json if you changed the weapons. It checks what rezbd doesn't: every index points at
    something that exists, each parent and child list agrees, the chain of free node slots never reaches a node in use,
    every node an animation names is in that world (an anim.zbd beside a world without its nodes crashes the mission as
    it starts), and every animation and model a weapon names is there.</p>
  <div id="gamez-check"><p>This check needs JavaScript.</p></div>
  <h2 class="display" id="edit">Edit a world's models (own texture, copied weapons, bigger bullets)</h2>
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
      added to a texture file; this tool doesn't add pictures yet, so until then the new name shows the placeholder.</p>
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
