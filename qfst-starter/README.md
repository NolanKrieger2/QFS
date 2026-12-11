# QFS-T Final Project

  Name: Nolan Krieger, sahana
  QU shortname: nakrieger

  ## Contributions
  Nolan

  ## When undelete can be trusted

  deleting a file deletes its chain in the FAT, undelete guesses that the blocks in the file are in an uninterupted row.  it can be trusted if the blocks were next to each other and nothing has used them, but if the file was split up, undelete could still work and give you incorrect data.

  ## What doesn't work
  everything works

  ## Extra Credit
  none

  ## AI Usage Statement

  Assignment: CSC310 Final Project, QFS-T

  Valgrind result: valgrind was run and showed no memory leaks or errors
  AI involvement level: substantial


  How I used AI:
  
  I used claude in the vs code terminal to write the code.


  What I verified myself:
  
  I ran all 7 programs using valgrind and there were no memory leaks or errors.  I also ran the test scripts from the starter code.  list information matched the sample listing.  round trip passed, damage.sh showed the right tags for the broken images, boundaries.sh picked the right block sizes.  Then i went through the example in the spec and made sure the FAT bytes and the listing matched, and the last undelete failed as it shouldve.  I then unzipped the final zip and ran make to make absolutely sure that everything built with no warnings.


  What I'm least confident about:
  
  im least confident about images that have block sizes larger than 512 bytes because I only tested reading, writing, deleting and undeleting files on images with 512 byte blocks.