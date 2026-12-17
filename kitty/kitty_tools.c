/*
 * kitty_tools.c - the small general-purpose helpers the KiTTY additions
 * reuse everywhere: string editing (right-trim, insert, delete, find a
 * substring), tests and sizes for files and directories, the decoding of a
 * .reg text value, a NULL-terminated string list (add, delete, move an entry
 * up), setting an environment variable. Nothing here knows about sessions,
 * windows or the registry. The declarations are in kitty_tools.h.
 */
#include "kitty_tools.h"

/* Remove, in place, the trailing characters belonging to `set` (right-trim).
   Replaces the while(strlen...) loops copied all over the place; safe on an
   empty string (never indexes s[-1]). Returns s. */
char *str_rtrim( char *s, const char *set ) {
	size_t l ;
	if( s == NULL ) return NULL ;
	l = strlen( s ) ;
	while( l > 0 && strchr( set, s[l-1] ) != NULL ) s[--l] = '\0' ;
	return s ;
}

/* Insert one string into another */
int insert( char * ch, const char * c, const int ipos ) {
	int i = ipos, len = strlen( c ), k ;
	if( ( ch == NULL ) || ( c == NULL ) ) return -1 ;
	if( len > 0 ) {
		if( (size_t) i > ( strlen( ch ) + 1 ) ) i = strlen( ch ) + 1 ;
		for( k = strlen( ch ) ; k >= ( i - 1 ) ; k-- ) ch[k + len] = ch[k] ;
		for( k = 0 ; k < len ; k++ ) ch[k + i - 1] = c[k] ; 
	}
	return strlen( ch ) ; 
}

/* Delete part of a string */
int del( char * ch, const int start, const int length ) {
	int k, len = strlen( ch ) ;
	if( ch == NULL ) return -1 ;
	if( ( start == 1 ) && ( length >= len ) ) { ch[0] = '\0' ; len = 0 ; }
	if( ( start > 0 ) && ( start <= len ) && ( length > 0 ) ) {
		for( k = start - 1 ; k < ( len - length ) ; k++ ) {
			if( k < ( len - length ) ) {
				ch[k] = ch[ k + length ] ;
			} else  {
				ch[k] = '\0' ;
			}
		}
		k = len - length ;
		if( ( start + length ) > len ) k = start - 1 ;
		ch[k] = '\0' ; 
	}
	return strlen( ch ) ; 
}

/* Find the position of one string inside another string */
int poss( const char * c, const char * ch ) {
	char * c1 , * ch1 , * cc ;
	int res ;
	if( ( ch == NULL ) || ( c == NULL ) ) return -1 ;
	if( ( c1 = (char *) malloc( strlen( c ) + 1 ) ) == NULL ) return -2 ;
	if( ( ch1 = (char *) malloc( strlen( ch ) + 1 ) ) == NULL ) { free( c1 ) ; return -3 ; }
	strcpy( c1, c ) ; strcpy( ch1, ch ) ;
	cc = (char *) strstr( ch1, c1 ) ;
	if( cc == NULL ) res = 0 ;
	else res = (int) ( cc - ch1 ) + 1 ;
	if( (size_t) res > strlen( ch ) ) res = 0 ;
	free( ch1 ) ;
	free( c1 ) ;
	return res ; 
}

// Test whether a file exists
int existfile( const char * filename ) {
	struct _stat statBuf ;
	
	if( filename == NULL ) return 0 ;
	if( strlen(filename)==0 ) return 0 ;
	if( _stat( filename, &statBuf ) == -1 ) return 0 ;
	
	if( ( statBuf.st_mode & _S_IFMT ) == _S_IFREG ) { return 1 ; }
	else { return 0 ; }
}

// Test whether a directory exists
int existdirectory( const char * filename ) {
	struct _stat statBuf ;
	
	if( filename == NULL ) return 0 ;
	if( strlen(filename)==0 ) return 0 ;
	if( _stat( filename, &statBuf ) == -1 ) return 0 ;
	
	if( ( statBuf.st_mode & _S_IFMT ) == _S_IFDIR ) { return 1 ; }
	else { return 0 ; }
}

/* Return the size of a file */
long filesize( const char * filename ) {
	FILE * fp ;
	long length ;

	if( filename == NULL ) return 0 ;
	if( strlen( filename ) <= 0 ) return 0 ;
	
	if( ( fp = fopen( filename, "r" ) ) == 0 ) return 0 ;
	
	fseek( fp, 0L, SEEK_END ) ;
	length = ftell( fp ) ;
	
	fclose( fp ) ;
	return length ;
}

/* A REG_SZ value of a .reg / .sav file, in place: \\ -> \, \" -> ".
 * Any other character after a backslash is kept with the backslash.
 * \\\\srv\\share (a UNC path) -> \\srv\share. */
void kitty_reg_sz_unescape( char * st ) {
	char *in = st, *out = st ;
	while( *in != '\0' ) {
		if( in[0] == '\\' && ( in[1] == '\\' || in[1] == '"' ) ) in++ ;
		*out++ = *in++ ;
	}
	*out = '\0' ;
}

// Add a string to a list of strings. The list (NULL-terminated, malloc'd;
// *plist NULL is an empty one) grows by the entry: a fixed array of 1024
// pointers was written past with more folders than that.
int StringList_Add( char ***plist, const char * name ) {
	char **list = *plist, **grown ;
	size_t i = 0 ;
	if( name == NULL ) return 1 ;
	while( list != NULL && list[i] != NULL ) {
		if( !stricmp( name, list[i] ) ) return 1 ;
		i++ ;
	}
	if( ( grown = (char**) realloc( list, ( i + 2 ) * sizeof(char*) ) ) == NULL ) return 0 ;
	*plist = list = grown ;
	list[i] = NULL ;
	if( ( list[i] = (char*) malloc( strlen( name ) + 1 ) ) == NULL ) return 0 ;
	strcpy( list[i], name ) ;
	list[i+1] = NULL ;
	return 1 ;
}

// Free a list StringList_Add built (NULL: nothing)
void StringList_Free( char **list ) {
	size_t i ;
	if( list == NULL ) return ;
	for( i = 0 ; list[i] != NULL ; i++ ) free( list[i] ) ;
	free( list ) ;
}

// Remove a string from a list of strings
void StringList_Del( char **list, const char * name ) {
	int i = 0 ;
	while( list[i] != NULL ) {
		if( strlen( list[i] ) > 0 )
			if( !strcmp( list[i], name ) ) {
				strcpy( list[i], "" ) ;
			}
		i++;
	}
}

// Reorder a list of strings by moving the selected one up one place
void StringList_Up( char **list, const char * name ) {
	char *buffer ;
	int i = 0 ;
	while( list[i] != NULL ) {
		if( !strcmp( list[i], name ) ) {
			if( i > 0 ) {
				buffer=(char*)malloc( strlen(list[i-1])+1 ) ;
				strcpy( buffer, list[i-1] ) ;
				free( list[i-1] ) ; list[i-1] = NULL ;
				list[i-1]=(char*)malloc( strlen(list[i])+1 ) ;
				strcpy( list[i-1], list[i] ) ;
				free( list[i] ) ;
				list[i] = (char*) malloc( strlen( buffer ) +1 ) ;
				strcpy( list[i], buffer );
				free( buffer );
			}
			return ;
		}
		i++ ;
	}
}

// Set an environment variable
int putenv (const char *string) ;
int set_env( char * name, char * value ) {
	int res = 0 ;
	char * buffer = NULL ;
	if( (buffer = (char*) malloc( strlen(name)+strlen(value)+2 ) ) == NULL ) return -1 ;
	sprintf( buffer,"%s=%s", name, value ) ; 
	res = putenv( (const char *) buffer ) ;
	free( buffer ) ;
	return res ;
}

/* The next line of a file in full (free() it); NULL at the end of the file. */
char *kitty_fgetline( FILE *fp ) {
	size_t cap = 256, len = 0 ;
	char *line, *grown ;
	if( fp == NULL || ( line = (char*)malloc( cap ) ) == NULL ) return NULL ;
	while( fgets( line + len, (int)( cap - len > 65536 ? 65536 : cap - len ), fp ) != NULL ) {
		len += strlen( line + len ) ;
		if( len > 0 && line[len-1] == '\n' ) return line ;
		if( cap - len < 2 ) {
			if( ( grown = (char*)realloc( line, cap * 2 ) ) == NULL ) { free( line ) ; return NULL ; }
			line = grown ;
			cap *= 2 ;
		}
	}
	if( len == 0 ) { free( line ) ; return NULL ; }
	return line ;
}

