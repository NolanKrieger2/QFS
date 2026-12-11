# QFS-T Final Project

  Name: Nolan Krieger, Sahana Sathyanarayanan
  QU shortname: nakrieger, ssathyanarayanan

  ## Contributions
  Nolan, Sahana Sathyanarayanan

  ## When undelete can be trusted

  deleting a file deletes its chain in the FAT, undelete guesses that the blocks in the file are in an uninterupted row.  it can be trusted if the blocks were next to each other and nothing has used them, but if the file was split up, undelete could still work and give you incorrect data.

  ## What doesn't work
 Everything is working.

  ## Extra Credit
  none

  ## AI Usage Statement - Nolan

  Assignment: CSC310 Final Project, QFS-T

  Valgrind result: valgrind was run and showed no memory leaks or errors
  AI involvement level: substantial


  How I used AI:
  
  I used claude in the vs code terminal to write the code.


  What I verified myself:
  
  I ran all 7 programs using valgrind and there were no memory leaks or errors.  I also ran the test scripts from the starter code.  list information matched the sample listing.  round trip passed, damage.sh showed the right tags for the broken images, boundaries.sh picked the right block sizes.  Then i went through the example in the spec and made sure the FAT bytes and the listing matched, and the last undelete failed as it shouldve.  I then unzipped the final zip and ran make to make absolutely sure that everything built with no warnings.


  What I'm least confident about:
  
  im least confident about images that have block sizes larger than 512 bytes because I only tested reading, writing, deleting and undeleting files on images with 512 byte blocks.

  ## AI Usage Statement - Sahana

  Assignment: CSC310 Final Project, QFS-T

  Valgrind result: Valgrind was run and showed no memory leaks or errors.
  AI involvement level: Substantial


  How I used AI:
  
  I used was able to write about 55% of the code myself, or at least the logic in pseudocode. I used Claude for the other 45%, to help with syntax, logic in some places and testing and debugging.



  What I verified myself:
  
  I ran all 7 programs they built with no errors or warnings. list_information output matches images/sample-listing.txt, and read_file copied notes.txt at the right size. tests/roundtrip.sh passes, and tests/damage.sh gives the expected tags on all six damaged images. Valgrind reports no errors for check_qfs including on the damaged images, delete_file, undelete_file and read_file. I also reviewed my functions so that I can explain how they work.

  What I'm least confident about:
  check_qfs on damaged images I haven't seen. The grader compares the set of tags, and a single fault can set off several. The six cases in damage.sh pass, but the hidden ones may combine faults. For example, a wrong total_blocks makes the checker use the superblock's numbers and might add a FAT tag that is not expected.  
  
 