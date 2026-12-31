# Views like the Finder's, and pictures that come by themselves

Asked for on Dec 31, 6:41 to 6:50, and agreed to at 6:44 ("sounds good to me").

## What it is for

Results and downloads are picked by eye. The pictures have to be as large as you like, and they have to be there without asking for them.

## Views

- Downloads and search results each have their own look, and keep it: Icons, List or Gallery, with its own size of pictures.
- **Icons:** pictures in a grid, in groups when wanted, with name, size and progress under or beside them.
- **List:** the list as it is, with pictures of any size.
- **Gallery:** the large view on top with everything it can do, and a strip of all the others below it. Left and right go to the next one, up and down through its pictures.
- Buttons for it are in the toolbar: Icons, List, Gallery; group and sort; a slider for the size; View Options. The View menu has the same, with the Finder's keys (⌘1, ⌘2, ⌘4, ⌘J). Pinching on the trackpad makes pictures larger or smaller.
- View Options: size, spacing, text size, label below or beside, item info, grouping, sorting, and "Use as Defaults", which gives both lists this look.
- Not in it: Columns. The sidebar and the details below do that here.
- The phone page gets grid or list, and small or large pictures.

## Pictures by themselves

- Pages are read as soon as results come in, for all rows: what is on screen first, then the rest, also while another tab is open. The search doesn't wait for it, and it doesn't wait for the search.
- The same torrent on two sites shares its pictures.
- Sites that check for a robot are read in Dio's own Chrome, by the Mediawright extension, one after another in one small window. When the site shows its check, that's the end of it for this site: nothing is ticked, nothing is tried again by itself, and "Look up details" stays. The helper in ~/.qbt-cf is not used for this.
- A video whose page has none gets stills from the file, when there is a magnet or torrent link without going to a page for it. Up to 6 results at a time, 3 stills each, 30 seconds for each result. Stills are kept, so the same result has them right away next time.
- A switch in the View menu turns the stills off, because each means joining that torrent for a moment.

## Ways it could be done

1. **On top of the lists (this one).** The list stays what it is, with its menus, keys and selection; the grid and the gallery lie on it and share its rows and its selection. Everything that works on a row goes on working.
2. A list view that does all three. QListView can't do columns, groups or the menus of the lists; all of it would have to be made again.
3. A page in a web view. Not at home in this app, and heavy.

## Plan

1. `Look`: the settings of one list. `PictureRow`, `PictureList`: any size.
2. `PictureGrid`: tiles, groups, strip; its own pictures, made away from the window's thread.
3. `PicturePane`: large form. `ListViews`: lays them over a list. Both lists get one.
4. `ViewBar`, `ViewOptions`, View menu.
5. Pages for all rows; stills by themselves; Chrome as reader (extension 3.6, Mediawright passes on the pair word).
6. Phone page.
7. Test copy: each view, dark and light, 2000 rows, keys, menus, drag and drop, groups, no pictures at all; then install.
