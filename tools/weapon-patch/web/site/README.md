# The check on the website

The site shows `../weapon-check.js`, `../gamez-check.js`, `../gamez-zbd.js`, `../mech3ax-gamez.wasm`, `../mech3ax-LICENSE.txt`, `../gamez-edit.js`, `../mech-check.js`, `../reader-zbd.js`, `../stock-diff.js`, `../stock-worlds.json`, `../turret-edit.js`, `../missile-edit.js`, `../mechlib-edit.js`, `../vehicle-edit.js`, `../pilot-read.js` and `../weapon-check.css` through a page
template:

1. Copy `page-weapons-check.php` into the theme, `weapon-check.js`, `gamez-check.js`, `gamez-zbd.js`, `mech3ax-gamez.wasm`, `mech3ax-LICENSE.txt`, `gamez-edit.js`, `mech-check.js`, `reader-zbd.js`, `stock-diff.js`, `stock-worlds.json`, `turret-edit.js`, `missile-edit.js`, `mechlib-edit.js`, `vehicle-edit.js` and `pilot-read.js` to `assets/js/` (the .wasm beside `gamez-edit.js`: the page fetches it from the folder it was loaded from; `mech3ax-LICENSE.txt`, mech3ax's EUPL 1.2 text, must be served with it, and the template's credit links it from `assets/js/`) and
   `weapon-check.css` to `assets/css/`.
2. In the theme's `functions.php`, inside the `wp_enqueue_scripts` action beside the other templates' files:

       if ( is_page_template( 'page-weapons-check.php' ) ) {
           $js  = 'assets/js/weapon-check.js';
           $css = 'assets/css/weapon-check.css';
           wp_enqueue_script( 're-weapon-check', get_theme_file_uri( $js ), array(), (string) filemtime( get_theme_file_path( $js ) ), array( 'in_footer' => true ) );
           $gz  = 'assets/js/gamez-check.js';
           wp_enqueue_script( 're-gamez-check', get_theme_file_uri( $gz ), array(), (string) filemtime( get_theme_file_path( $gz ) ), array( 'in_footer' => true ) );
           $gz2 = 'assets/js/gamez-zbd.js';
           wp_enqueue_script( 're-gamez-zbd', get_theme_file_uri( $gz2 ), array(), (string) filemtime( get_theme_file_path( $gz2 ) ), array( 'in_footer' => true ) );
           $ge  = 'assets/js/gamez-edit.js';
           wp_enqueue_script( 're-gamez-edit', get_theme_file_uri( $ge ), array( 're-gamez-check', 're-gamez-zbd' ), (string) filemtime( get_theme_file_path( $ge ) ), array( 'in_footer' => true ) );
           $mc  = 'assets/js/mech-check.js';
           wp_enqueue_script( 're-mech-check', get_theme_file_uri( $mc ), array( 're-weapon-check', 're-gamez-check' ), (string) filemtime( get_theme_file_path( $mc ) ), array( 'in_footer' => true ) );
           $rz  = 'assets/js/reader-zbd.js';
           wp_enqueue_script( 're-reader-zbd', get_theme_file_uri( $rz ), array(), (string) filemtime( get_theme_file_path( $rz ) ), array( 'in_footer' => true ) );
           $sd  = 'assets/js/stock-diff.js';
           wp_enqueue_script( 're-stock-diff', get_theme_file_uri( $sd ), array( 're-reader-zbd' ), (string) filemtime( get_theme_file_path( $sd ) ), array( 'in_footer' => true ) );
           $te  = 'assets/js/turret-edit.js';
           wp_enqueue_script( 're-turret-edit', get_theme_file_uri( $te ), array( 're-mech-check', 're-reader-zbd' ), (string) filemtime( get_theme_file_path( $te ) ), array( 'in_footer' => true ) );
           $me  = 'assets/js/missile-edit.js';
           wp_enqueue_script( 're-missile-edit', get_theme_file_uri( $me ), array( 're-reader-zbd', 're-stock-diff' ), (string) filemtime( get_theme_file_path( $me ) ), array( 'in_footer' => true ) );
           $ml  = 'assets/js/mechlib-edit.js';
           wp_enqueue_script( 're-mechlib-edit', get_theme_file_uri( $ml ), array( 're-gamez-zbd' ), (string) filemtime( get_theme_file_path( $ml ) ), array( 'in_footer' => true ) );
           $ve  = 'assets/js/vehicle-edit.js';
           wp_enqueue_script( 're-vehicle-edit', get_theme_file_uri( $ve ), array( 're-gamez-edit', 're-reader-zbd' ), (string) filemtime( get_theme_file_path( $ve ) ), array( 'in_footer' => true ) );
           $pr  = 'assets/js/pilot-read.js';
           wp_enqueue_script( 're-pilot-read', get_theme_file_uri( $pr ), array( 're-weapon-check' ), (string) filemtime( get_theme_file_path( $pr ) ), array( 'in_footer' => true ) );
           wp_enqueue_style( 're-weapon-check', get_theme_file_uri( $css ), array(), (string) filemtime( get_theme_file_path( $css ) ) );
       }

3. Make a page with the template "Weapons Check".

The page loads nothing else and sends nothing: the files are read in the browser and never uploaded or kept.
`gamez-check.js` runs its check in a Web Worker made from its own URL, so it must be served from the site itself
(same origin), as the theme's assets are. `mech-check.js` needs `weapon-check.js` before it, and reads zips with
`gamez-check.js`'s reader. `turret-edit.js` needs `mech-check.js` (its turret rules) and `reader-zbd.js` (the reader.zbd format)
before it. `missile-edit.js` needs `reader-zbd.js` and `stock-diff.js` before it. `mechlib-edit.js` needs `gamez-zbd.js` before
it and fetches `mech3ax-gamez.wasm` from its own folder. `vehicle-edit.js` needs `gamez-edit.js` (its model copier and its
wasm) and `reader-zbd.js` before it. `pilot-read.js` needs `weapon-check.js` (its weapon-rows.txt reader) before it. `stock-diff.js` (what's already
changed from the game's own files, shown by every section) needs `reader-zbd.js`, and fetches `stock-worlds.json` from
its own folder the first time a world is compared. Both hold only checksums, made by `../../make_stock_sums.js`.
